#!/usr/bin/env python3
"""
1:1 Dual-DXBC Equivalence Comparator for UExplorer.

Supports two verification modes:
  1) --offline-fxc <export_dir_or_all_root>
     Translates pak DXBC via headless verify_translator.exe -> dumps UE5 graph JSON ->
     synthesizes canonical UE5 MaterialTemplate HLSL -> compiles to real SM5 DXBC via fxc.exe ->
     runs BOTH pak SM5 DXBC and FXC-compiled SM5 DXBC through DxbcVM and compares every output!
  2) --live <hlsl_report_or_dir>
     Compares Pak SM5 DXBC vs real UE 5.9 compiled SM5 DXBC from *_hlslreport.txt / *_audit.json.

Usage:
  python tools/compare_dxbc_1to1.py --offline-fxc <material_dir>
  python tools/compare_dxbc_1to1.py --offline-fxc --all <exports_root>
  python tools/compare_dxbc_1to1.py --live <hlsl_report.txt>
"""
import json
import math
import os
import re
import struct
import subprocess
import sys
import tempfile
from typing import Any, Dict, List, Optional, Tuple

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
if TOOLS_DIR not in sys.path:
    sys.path.insert(0, TOOLS_DIR)

from verify_material import (  # noqa: E402
    DxbcVM,
    RawU32,
    _extract_rvt_info,
    eval_vs_wpo,
    _find_prop,
    _rel_diff,
    make_test_envs,
    parse_asm,
)

DEFAULT_FXC = r"C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\fxc.exe"
DEFAULT_TRANSLATOR = os.path.join(TOOLS_DIR, "headless_ue5", "verify_translator.exe")

# UE 4.27 (Fortnite 17.50) ShadingModel IDs -> GBuffer o2.w = (ID + 32) / 255
UE_SM_ENUM_TO_ID = {
    0: 0,   # MSM_Unlit
    1: 1,   # MSM_DefaultLit
    2: 2,   # MSM_Subsurface
    3: 3,   # MSM_PreintegratedSkin
    4: 4,   # MSM_ClearCoat
    5: 5,   # MSM_SubsurfaceProfile
    6: 6,   # MSM_TwoSidedFoliage
    7: 7,   # MSM_Hair
    8: 8,   # MSM_Cloth
    9: 9,   # MSM_Eye
    10: 10, # MSM_SingleLayerWater
    11: 11, # MSM_ThinTranslucent
}


class FxcHlslSynthesizer:
    """Synthesizes compilable SM5 HLSL from a translated UE5 material graph JSON."""

    def __init__(self, graph: dict, mat: dict):
        self.graph = graph
        self.mat = mat
        self.nodes = {n["id"]: n for n in graph.get("Nodes", [])}
        self.props = graph.get("Props", {})

        self.ps_tex_slots: Dict[str, str] = dict(mat.get("PsTextureSlots", {}))
        self.vs_tex_slots: Dict[str, str] = dict(mat.get("VsTextureSlots", {})) or dict(self.ps_tex_slots)
        self.active_tex_slots: Dict[str, str] = self.ps_tex_slots
        self.active_param_names: Dict[str, str] = dict(mat.get("PsTextureParamNames", {}))
        self.tex_name_to_reg: Dict[str, str] = {}
        for t_reg, t_key in self.active_tex_slots.items():
            self.tex_name_to_reg.setdefault(t_key, t_reg)
        self.next_free_t = 0
        while f"t{self.next_free_t}" in self.active_tex_slots:
            self.next_free_t += 1

        # MatCB (b2 in FXC PS, b2 in FXC VS): pack Scalar/Vector/MPC defaults deterministically
        self.param_cb_slots: List[List[float]] = []
        self.scalar_slot_map: Dict[str, Tuple[int, int]] = {}
        self.vector_slot_map: Dict[str, int] = {}
        self.emitted_nodes: Dict[int, Tuple[str, int]] = {}
        self.emitted_rvts: Dict[int, Dict[str, Tuple[str, int]]] = {}
        self.custom_funcs: List[str] = []
        self.lines: List[str] = []
        self.vol_tex_regs: set = set()

    def _alloc_scalar_slot(self, key: str, default_val: float) -> str:
        if key not in self.scalar_slot_map:
            # Find partial slot or allocate new
            placed = False
            for si, slot in enumerate(self.param_cb_slots):
                if f"vec@{si}" in self.vector_slot_map.values():
                    continue
            slot_idx = len(self.param_cb_slots)
            self.param_cb_slots.append([float(default_val), 0.0, 0.0, 0.0])
            self.scalar_slot_map[key] = (slot_idx, 0)
        si, comp = self.scalar_slot_map[key]
        return f"MatCB[{si}].{'xyzw'[comp]}"

    def _alloc_vector_slot(self, key: str, default_rgba: List[float]) -> str:
        if key not in self.vector_slot_map:
            slot_idx = len(self.param_cb_slots)
            vals = [float(x) for x in default_rgba[:4]]
            while len(vals) < 4:
                vals.append(0.0)
            self.param_cb_slots.append(vals)
            self.vector_slot_map[key] = slot_idx
        si = self.vector_slot_map[key]
        return f"MatCB[{si}]"

    def _resolve_tex_reg(self, tex_key: str, param_name: str = "") -> str:
        for t_reg, pname in self.active_param_names.items():
            if pname and pname == param_name:
                return t_reg
        if tex_key in self.tex_name_to_reg:
            return self.tex_name_to_reg[tex_key]
        t_reg = f"t{self.next_free_t}"
        self.next_free_t += 1
        self.tex_name_to_reg[tex_key] = t_reg
        self.active_tex_slots[t_reg] = tex_key
        return t_reg

    @staticmethod
    def _f(v: float) -> str:
        fv = float(v)
        if not math.isfinite(fv):
            fv = 0.0
        return repr(fv)

    @staticmethod
    def _slice_expr(expr: str, ch: int, pin: str) -> Tuple[str, int]:
        p = (pin or "").upper()
        if p in ("R", "X"):
            return f"({expr}).xxxx", 1
        if p in ("G", "Y"):
            return f"({expr}).yyyy", 1
        if p in ("B", "Z"):
            return f"({expr}).zzzz", 1
        if p in ("A", "W"):
            return f"({expr}).wwww", 1
        if p == "RGB":
            return f"float4(({expr}).xyz, ({expr}).x)", 3
        if p == "PIXELPOSITION":
            return f"float4(({expr}).xy * View_ViewSizeAndInvSize.xy, 0.0f, 0.0f)", 2
        return expr, ch

    def _emit_node(self, nid: int, pin: str = "") -> Tuple[str, int]:
        n = self.nodes[nid]
        c = n["cls"]
        if c in ("UMaterialExpressionRuntimeVirtualTextureSample", "UMaterialExpressionRuntimeVirtualTextureSampleParameter"):
            def get_in(dst_pin: str, default_val: float = 0.0) -> Tuple[str, int]:
                for link in n.get("in", []):
                    if not dst_pin or link["dst"].lower() == dst_pin.lower():
                        if link["id"] in self.nodes:
                            return self._emit_node(link["id"], link["src"])
                f = self._f(default_val)
                return f"float4({f},{f},{f},{f})", 1
            def has_in(dst_pin: str) -> bool:
                return any(l["dst"].lower() == dst_pin.lower() and l["id"] in self.nodes for l in n.get("in", []))
            if nid not in self.emitted_rvts:
                ri = _extract_rvt_info(self.mat)
                layers = ri["layers"]
                for tr in layers:
                    self.active_tex_slots[tr] = tr
                if has_in("Coordinates"):
                    cv, _ = get_in("Coordinates", 0.0)
                    uv_raw = f"({cv}).xy"
                else:
                    wp_v, _ = get_in("WorldPosition", 0.0) if has_in("WorldPosition") else ("float4(inp.WorldPos.xyz, 0.0f)", 3)
                    org, ua, va = ri["origin"], ri["u_axis"], ri["v_axis"]
                    ps, ts = ri["page_scale"], ri["tile_scale"]
                    self.lines.append(f"    float3 rvt_p_{nid} = ({wp_v}).xyz - float3({self._f(org[0])},{self._f(org[1])},{self._f(org[2])});")
                    uv_raw = (
                        f"float2(dot(rvt_p_{nid}, float3({self._f(ua[0])},{self._f(ua[1])},{self._f(ua[2])})) * {self._f(ps[0])}, "
                        f"dot(rvt_p_{nid}, float3({self._f(va[0])},{self._f(va[1])},{self._f(va[2])})) * {self._f(ps[1])})"
                    )
                    self.lines.append(f"    float2 rvt_uv0_{nid} = {uv_raw};")
                    uv_raw = f"rvt_uv0_{nid}"
                ts = ri["tile_scale"]
                self.lines.append(f"    float2 rvt_uv_{nid} = frac(clamp({uv_raw}, float2(0.0f, 0.0f), float2(0.999985f, 0.999985f)) * float2({self._f(ts[0])}, {self._f(ts[1])}));")
                self.lines.append(f"    float4 rvt_s0_{nid} = Tex_{layers[0]}.Sample(Samp0, rvt_uv_{nid});")
                self.lines.append(f"    float4 rvt_s1_{nid} = Tex_{layers[1]}.Sample(Samp0, rvt_uv_{nid});")
                self.lines.append(f"    float4 rvt_s2_{nid} = Tex_{layers[2]}.Sample(Samp0, rvt_uv_{nid});")
                mt = int(n.get("mt", 0))
                if mt in (4, 5):
                    self.lines.append(f"    float rvt_sc_{nid} = 1.0f / (rvt_s0_{nid}.z * 31.875f + 1.0f);")
                    self.lines.append(f"    float rvt_co_{nid} = (rvt_s0_{nid}.x - (128.0f / 255.0f)) * rvt_sc_{nid};")
                    self.lines.append(f"    float rvt_cg_{nid} = (rvt_s0_{nid}.y - (128.0f / 255.0f)) * rvt_sc_{nid};")
                    self.lines.append(f"    float4 rvt_bc_{nid} = float4(rvt_s0_{nid}.w + rvt_co_{nid} - rvt_cg_{nid}, rvt_s0_{nid}.w + rvt_cg_{nid}, rvt_s0_{nid}.w - rvt_co_{nid} - rvt_cg_{nid}, 1.0f);")
                else:
                    self.lines.append(f"    float4 rvt_bc_{nid} = float4(rvt_s0_{nid}.xyz, 1.0f);")
                self.lines.append(f"    float2 rvt_nxy_{nid} = rvt_s1_{nid}.xy * (255.0f / 127.0f) - 1.0f;")
                self.lines.append(f"    float rvt_nz_{nid} = sqrt(max(0.0f, 1.0f - dot(rvt_nxy_{nid}, rvt_nxy_{nid}))) * (rvt_s2_{nid}.z * 2.0f - 1.0f);")
                self.lines.append(f"    float4 rvt_nrm_{nid} = float4(rvt_nxy_{nid}, rvt_nz_{nid}, 1.0f);")
                spec_src = f"rvt_s2_{nid}.xxxx" if mt in (4, 5) else f"rvt_s1_{nid}.xxxx"
                rough_src = f"rvt_s2_{nid}.yyyy" if mt in (4, 5) else f"rvt_s1_{nid}.yyyy"
                self.emitted_rvts[nid] = {
                    "basecolor": (f"rvt_bc_{nid}", 3),
                    "specular": (spec_src, 1),
                    "roughness": (rough_src, 1),
                    "normal": (f"rvt_nrm_{nid}", 3),
                    "mask": (f"rvt_s2_{nid}.wwww", 1),
                }
            outs = self.emitted_rvts[nid]
            return outs.get((pin or "basecolor").lower(), outs["basecolor"])

        if nid in self.emitted_nodes:
            var, ch = self.emitted_nodes[nid]
            return self._slice_expr(var, ch, pin)

        def get_in(dst_pin: str, default_val: float = 0.0) -> Tuple[str, int]:
            for link in n.get("in", []):
                if not dst_pin or link["dst"].lower() == dst_pin.lower():
                    if link["id"] in self.nodes:
                        return self._emit_node(link["id"], link["src"])
            f = self._f(default_val)
            return f"float4({f},{f},{f},{f})", 1

        def has_in(dst_pin: str) -> bool:
            return any(l["dst"].lower() == dst_pin.lower() and l["id"] in self.nodes for l in n.get("in", []))

        ch = 1
        expr = "float4(0.0f,0.0f,0.0f,0.0f)"

        if c == "UMaterialExpressionNamedRerouteUsage":
            decl_id = n.get("decl", -1)
            if decl_id in self.nodes:
                return self._emit_node(decl_id, pin)
        elif c == "UMaterialExpressionNamedRerouteDeclaration":
            expr, ch = get_in("Input", 0.0)
        elif c == "UMaterialExpressionConstant":
            r = self._f(n["r"])
            expr = f"float4({r},{r},{r},{r})"; ch = 1
        elif c == "UMaterialExpressionConstant2Vector":
            r, g = self._f(n["r"]), self._f(n["g"])
            expr = f"float4({r},{g},0.0,0.0)"; ch = 2
        elif c == "UMaterialExpressionConstant3Vector":
            rgb = [self._f(x) for x in n["rgb"]]
            expr = f"float4({rgb[0]},{rgb[1]},{rgb[2]},1.0)"; ch = 3
        elif c == "UMaterialExpressionConstant4Vector":
            rgba = [self._f(x) for x in n["rgba"]]
            expr = f"float4({rgba[0]},{rgba[1]},{rgba[2]},{rgba[3]})"; ch = 4
        elif c == "UMaterialExpressionScalarParameter":
            ref = self._alloc_scalar_slot(f"S:{n.get('name', nid)}", float(n["val"]))
            expr = f"float4({ref},{ref},{ref},{ref})"; ch = 1
        elif c == "UMaterialExpressionVectorParameter":
            ref = self._alloc_vector_slot(f"V:{n.get('name', nid)}", n["rgba"])
            expr = ref; ch = 3
        elif c == "UMaterialExpressionCollectionParameter":
            ch = n.get("ch", 4)
            ref = self._alloc_vector_slot(f"MPC:{n.get('name', nid)}", n["rgba"])
            expr = ref if ch > 1 else f"float4({ref}.x,{ref}.x,{ref}.x,{ref}.x)"
        elif c == "UMaterialExpressionTextureCoordinate":
            uv = n["uv"]
            if "MD_UI" in str(self.mat.get("MaterialDomain", "")):
                if uv == 0:
                    expr = "float4(inp.UV0.xy * inp.UV1.xy, 0.0f, 0.0f)"
                elif uv == 1:
                    expr = "float4(inp.UV0.xy, 0.0f, 0.0f)"
                elif uv == 2:
                    expr = "float4(inp.UV1.xy, 0.0f, 0.0f)"
                else:
                    expr = "float4(inp.UV2.xy, 0.0f, 0.0f)"
            else:
                if uv == 0:
                    expr = "float4(inp.UV0.xy, 0.0f, 0.0f)"
                elif uv in (1, 2):
                    expr = "float4(inp.UV1.xy, 0.0f, 0.0f)"
                else:
                    expr = "float4(inp.UV2.xy, 0.0f, 0.0f)"
            ch = 2
        elif c == "UMaterialExpressionVertexColor":
            expr = "inp.VCol"; ch = 3
        elif c == "UMaterialExpressionParticleColor":
            expr = "float4(1.0f,1.0f,1.0f,1.0f)"; ch = 4
        elif c == "UMaterialExpressionParticleRandom":
            expr = "float4(0.5f,0.5f,0.5f,0.5f)"; ch = 1
        elif c == "UMaterialExpressionParticleMacroUV":
            expr = "float4(((inp.SvPos.xy - View_ViewRectMin.xy) * View_ViewSizeAndInvSize.zw - 0.5f) * float2(2.0f, -2.0f) - float2(0.5f, 0.5f), 0.0f, 0.0f)"; ch = 2
        elif c == "UMaterialExpressionDynamicParameter":
            expr = "float4(1.0f,1.0f,1.0f,1.0f)"; ch = 4
        elif c == "UMaterialExpressionCameraPositionWS":
            expr = "float4(View_WorldCameraOrigin.xyz, 1.0f)"; ch = 3
        elif c == "UMaterialExpressionScreenPosition":
            expr = "float4((inp.SvPos.xy - View_ViewRectMin.xy) * View_ViewSizeAndInvSize.zw, 0.0f, 0.0f)"; ch = 2
        elif c == "UMaterialExpressionPixelDepth":
            expr = "float4(200.0f,200.0f,200.0f,200.0f)"; ch = 1
        elif c == "UMaterialExpressionDepthFade":
            op_v, _ = get_in("InOpacity", n.get("op", 1.0)) if has_in("InOpacity") else (f"float4({self._f(n.get('op',1.0))},{self._f(n.get('op',1.0))},{self._f(n.get('op',1.0))},{self._f(n.get('op',1.0))})", 1)
            fd_v, _ = get_in("FadeDistance", n.get("fd", 100.0)) if has_in("FadeDistance") else (f"float4({self._f(n.get('fd',100.0))},{self._f(n.get('fd',100.0))},{self._f(n.get('fd',100.0))},{self._f(n.get('fd',100.0))})", 1)
            expr = f"(({op_v}) * saturate((200.0f - 200.0f) / max(({fd_v}).x, 1e-5f)))"; ch = 1
        elif c == "UMaterialExpressionTransform":
            v, ch = get_in("", 0.0)
            st, dt = n.get("st", 1), n.get("dt", 2)
            if st == 1 and dt == 2:
                expr = f"float4({v}.x * Prim_L2W0.xyz + {v}.y * Prim_L2W1.xyz + {v}.z * Prim_L2W2.xyz, {v}.w)"
            elif st == 2 and dt == 1:
                expr = f"float4({v}.x * Prim_W2L0.xyz + {v}.y * Prim_W2L1.xyz + {v}.z * Prim_W2L2.xyz, {v}.w)"
            else:
                expr = v
        elif c in ("UMaterialExpressionVertexNormalWS", "UMaterialExpressionPixelNormalWS"):
            expr = "float4(inp.TangZ.xyz, 1.0f)"; ch = 3
        elif c == "UMaterialExpressionVertexTangentWS":
            expr = "float4(inp.TangX.xyz, 0.0f)"; ch = 3
        elif c == "UMaterialExpressionCameraVectorWS":
            expr = "float4(View_CamDir.xyz, 0.0f)"; ch = 3
        elif c == "UMaterialExpressionWorldPosition":
            if int(n.get("wpt", 0)) in (2, 3):
                expr = "float4(inp.WorldPos.xyz + View_PreViewTranslation.xyz, 0.0f)"; ch = 3
            else:
                expr = "float4(inp.WorldPos.xyz, 0.0f)"; ch = 3
        elif c in ("UMaterialExpressionObjectPositionWS", "UMaterialExpressionActorPositionWS"):
            expr = "float4(Prim_ObjPos.xyz, 0.0f)"; ch = 3
        elif c == "UMaterialExpressionObjectOrientation":
            expr = "float4(0.0f, 1.0f, 0.0f, 0.0f)"; ch = 3
        elif c == "UMaterialExpressionPerInstanceRandom":
            expr = "float4(0.5f, 0.5f, 0.5f, 0.5f)"; ch = 1
        elif c == "UMaterialExpressionPreSkinnedPosition":
            expr = "float4(inp.WorldPos.xyz - Prim_ObjPos.xyz, 1.0f)"; ch = 3
        elif c == "UMaterialExpressionPreSkinnedNormal":
            expr = "float4(0.0f, 0.0f, 1.0f, 0.0f)"; ch = 3
        elif c == "UMaterialExpressionPreSkinnedLocalBounds":
            p_up = (pin or "").upper()
            if p_up == "MIN":
                expr = "float4(-100.0f, -100.0f, -100.0f, 0.0f)"; ch = 3
            else:
                expr = "float4(100.0f, 100.0f, 100.0f, 0.0f)"; ch = 3
        elif c == "UMaterialExpressionSkyAtmosphereLightDirection":
            expr = "float4(0.0f, 0.0f, 1.0f, 0.0f)"; ch = 3
        elif c in ("UMaterialExpressionSkyAtmosphereLightIlluminanceOnGround",
                   "UMaterialExpressionSkyAtmosphereLightDiskLuminance",
                   "UMaterialExpressionSkyAtmosphereViewLuminance"):
            expr = "float4(1.0f, 1.0f, 1.0f, 1.0f)"; ch = 3
        elif c == "UMaterialExpressionObjectRadius":
            expr = "float4(100.0f,100.0f,100.0f,100.0f)"; ch = 1
        elif c == "UMaterialExpressionViewProperty":
            prop_id = int(n.get("prop", 0))
            if prop_id in (0, 3):
                expr = "float4(View_ViewSizeAndInvSize.xy, 0.0f, 0.0f)"; ch = 2
            elif prop_id == 2:
                expr = "float4(1.0f, 1.0f, 0.0f, 0.0f)"; ch = 2
            elif prop_id == 19:
                expr = "View_RealTime.xxxx"; ch = 1
            else:
                expr = "float4(1.0f,1.0f,0.0f,0.0f)"; ch = 1
        elif c == "UMaterialExpressionTime":
            expr = "float4(View_RealTime.zzzz)"; ch = 1
        elif c == "UMaterialExpressionTwoSidedSign":
            expr = "float4(1.0f,1.0f,1.0f,1.0f)"; ch = 1
        elif c in ("UMaterialExpressionTextureSampleParameter2D", "UMaterialExpressionTextureSample", "UMaterialExpressionTextureSampleParameterVolume"):
            if has_in("UVs"):
                uv_v, _ = get_in("UVs", 0.0)
            elif has_in("Coordinates"):
                uv_v, _ = get_in("Coordinates", 0.0)
            else:
                uv_v = "float4(inp.UV0.xy, 0.0f, 0.0f)"
            t_reg = self._resolve_tex_reg(n.get("tex", ""), n.get("param", n.get("name", "")))
            var_s = f"texsamp_{nid}"
            if c == "UMaterialExpressionTextureSampleParameterVolume" or bool(n.get("vol", False)):
                self.vol_tex_regs.add(t_reg)
                self.lines.append(f"    float4 {var_s} = Tex_{t_reg}.Sample(Samp0, ({uv_v}).xyz);")
            else:
                self.lines.append(f"    float4 {var_s} = Tex_{t_reg}.Sample(Samp0, ({uv_v}).xy);")
            if n.get("stype") == 3:
                expr = f"float4({var_s}.xyz * 2.0f - 1.0f, {var_s}.w)"
            else:
                expr = var_s
            ch = 3
        elif c == "UMaterialExpressionSceneTexture":
            if has_in("UVs"):
                uv_v, _ = get_in("UVs", 0.0)
            elif has_in("Coordinates"):
                uv_v, _ = get_in("Coordinates", 0.0)
            else:
                uv_v = "float4((inp.SvPos.xy - View_ViewRectMin.xy) * View_ViewSizeAndInvSize.zw, 0.0f, 0.0f)"
            stid = int(n.get("stid", 14))
            if stid in (1, 13):
                expr = "float4(200.0f,200.0f,200.0f,200.0f)"; ch = 4
            elif stid == 8:
                wn_reg = next((r for r, v in self.mat.get("PsTextureSlots", {}).items() if v == "__SceneWorldNormal__"), "")
                if not wn_reg:
                    wn_reg = next((r for r, v in self.active_tex_slots.items() if v == "__SceneWorldNormal__"), "t3")
                self.active_tex_slots.setdefault(wn_reg, "__SceneWorldNormal__")
                var_s = f"texsamp_{nid}"
                self.lines.append(f"    float4 {var_s} = Tex_{wn_reg}.Sample(Samp0, ({uv_v}).xy);")
                expr = f"float4({var_s}.xyz * 2.0f - 1.0f, {var_s}.w)"; ch = 4
            else:
                loose = self.mat.get("PsLooseTextureRegs", ["t3"])
                t_reg = (loose[0] if loose else "t3") if stid == 14 else "t0"
                self.active_tex_slots.setdefault(t_reg, t_reg)
                var_s = f"texsamp_{nid}"
                self.lines.append(f"    float4 {var_s} = Tex_{t_reg}.Sample(Samp0, ({uv_v}).xy);")
                expr = var_s; ch = 4
        elif c == "UMaterialExpressionSceneColor":
            if has_in("Input"):
                uv_v, _ = get_in("Input", 0.0)
            else:
                uv_v = "float4((inp.SvPos.xy - View_ViewRectMin.xy) * View_ViewSizeAndInvSize.zw, 0.0f, 0.0f)"
            # Match SceneColor register with PAK's loose SceneColor slot (usually t3), same as SceneTexture(14).
            loose = self.mat.get("PsLooseTextureRegs", ["t3"])
            t_reg = loose[0] if loose else "t3"
            self.active_tex_slots.setdefault(t_reg, t_reg)
            var_s = f"texsamp_{nid}"
            self.lines.append(f"    float4 {var_s} = Tex_{t_reg}.Sample(Samp0, ({uv_v}).xy);")
            expr = f"float4(pow(max({var_s}.xyz, 0.0f), 4.0f) * 10.0f * View_PreExposure.z, {var_s}.w)"; ch = 4
        elif c == "UMaterialExpressionShadingModel":
            v = self._f(UE_SM_ENUM_TO_ID.get(int(n.get("sm", 1)), 1))
            expr = f"float4({v},{v},{v},{v})"; ch = 1
        elif c == "UMaterialExpressionDDX":
            a, ch = get_in("Value", 0.0); expr = f"ddx({a})"
        elif c == "UMaterialExpressionDDY":
            a, ch = get_in("Value", 0.0); expr = f"ddy({a})"
        elif c == "UMaterialExpressionComponentMask":
            sv, _ = get_in("", 0.0)
            m = n["mask"]
            chars = "".join("xyzw"[i] for i, flag in enumerate(m) if flag) or "x"
            ch = len(chars)
            pad = chars + (chars[-1] * (4 - len(chars)))
            expr = f"({sv}).{pad[:4]}"
        elif c == "UMaterialExpressionAppendVector":
            a, ca = get_in("A", 0.0)
            b, cb = get_in("B", 0.0)
            parts = [f"({a}).{'xyzw'[i]}" for i in range(ca)] + [f"({b}).{'xyzw'[i]}" for i in range(cb)]
            ch = min(4, len(parts)) or 1
            while len(parts) < 4:
                parts.append("0.0f")
            expr = f"float4({','.join(parts[:4])})"
        elif c == "UMaterialExpressionAdd":
            a, ca = get_in("A", n["ca"]); b, cb = get_in("B", n["cb"])
            ch = max(ca, cb); expr = f"(({a}) + ({b}))"
        elif c == "UMaterialExpressionSubtract":
            a, ca = get_in("A", n["ca"]); b, cb = get_in("B", n["cb"])
            ch = max(ca, cb); expr = f"(({a}) - ({b}))"
        elif c == "UMaterialExpressionMultiply":
            a, ca = get_in("A", n["ca"]); b, cb = get_in("B", n["cb"])
            ch = max(ca, cb); expr = f"(({a}) * ({b}))"
        elif c == "UMaterialExpressionDivide":
            a, ca = get_in("A", n["ca"]); b, cb = get_in("B", n["cb"])
            ch = max(ca, cb); expr = f"(abs({b}) > 1e-12 ? (({a}) / (abs({b}) > 1e-12 ? ({b}) : 1.0)) : float4(0.0,0.0,0.0,0.0))"
        elif c == "UMaterialExpressionMin":
            a, ca = get_in("A", n["ca"]); b, cb = get_in("B", n["cb"])
            ch = max(ca, cb); expr = f"min({a}, {b})"
        elif c == "UMaterialExpressionMax":
            a, ca = get_in("A", n["ca"]); b, cb = get_in("B", n["cb"])
            ch = max(ca, cb); expr = f"max({a}, {b})"
        elif c == "UMaterialExpressionClamp":
            x, cx = get_in("Input", 0.0)
            mn, _ = get_in("Min", n.get("cmin", 0.0))
            mx, _ = get_in("Max", n.get("cmax", 1.0))
            cmode = n.get("cmode", 0)
            ch = cx
            if cmode == 1: expr = f"max({x}, {mn})"
            elif cmode == 2: expr = f"min({x}, {mx})"
            else: expr = f"clamp({x}, {mn}, {mx})"
        elif c == "UMaterialExpressionPower":
            a, ca = get_in("Base", 0.0)
            b, cb = get_in("Exp", n["ce"]) if has_in("Exp") else get_in("Exponent", n["ce"])
            ch = max(ca, cb); expr = f"(({a}) <= 0.0 ? float4(0.0,0.0,0.0,0.0) : pow(max({a}, 1e-12), {b}))"
        elif c == "UMaterialExpressionLinearInterpolate":
            a, ca = get_in("A", n["ca"]); b, cb = get_in("B", n["cb"]); al, _ = get_in("Alpha", n["cal"])
            ch = max(ca, cb); expr = f"lerp({a}, {b}, {al})"
        elif c == "UMaterialExpressionDotProduct":
            a, ca = get_in("A", 0.0); b, cb = get_in("B", 0.0)
            lanes = max(ca, cb)
            if lanes <= 1: expr = f"((({a}).x * ({b}).x).xxxx)"
            elif lanes == 2: expr = f"dot(({a}).xy, ({b}).xy).xxxx"
            elif lanes == 3: expr = f"dot(({a}).xyz, ({b}).xyz).xxxx"
            else: expr = f"dot({a}, {b}).xxxx"
            ch = 1
        elif c == "UMaterialExpressionCrossProduct":
            a, _ = get_in("A", 0.0); b, _ = get_in("B", 0.0)
            expr = f"float4(cross(({a}).xyz, ({b}).xyz), 0.0f)"; ch = 3
        elif c == "UMaterialExpressionNormalize":
            a, ch = get_in("VectorInput", 0.0)
            sw = "xyzw"[:max(1, ch)]
            if ch == 1:
                expr = f"float4((({a}).x != 0.0 ? sign(({a}).x) : 0.0).xxx, 0.0)"
            elif ch == 2:
                expr = f"float4((dot(({a}).xy, ({a}).xy) > 1e-12 ? normalize(({a}).xy) : float2(0.0,0.0)), 0.0, 0.0)"
            else:
                expr = f"float4((dot(({a}).xyz, ({a}).xyz) > 1e-12 ? normalize(({a}).xyz) : float3(0.0,0.0,0.0)), 0.0)"
        elif c == "UMaterialExpressionDistance":
            a, ca = get_in("A", 0.0); b, cb = get_in("B", 0.0)
            lanes = max(ca, cb); sw = "xyzw"[:max(1, lanes)]
            expr = f"distance(({a}).{sw}, ({b}).{sw}).xxxx"; ch = 1
        elif c == "UMaterialExpressionLength":
            a, ca = get_in("", 0.0)
            sw = "xyzw"[:max(1, ca)]
            expr = f"length(({a}).{sw}).xxxx"; ch = 1
        elif c == "UMaterialExpressionSmoothStep":
            mn, _ = get_in("Min", n.get("cmin", 0.0))
            mx, _ = get_in("Max", n.get("cmax", 1.0))
            val, cv = get_in("Value", n.get("cval", 0.0))
            expr = f"smoothstep({mn}, {mx}, {val})"; ch = cv
        elif c == "UMaterialExpressionPanner":
            coord, _ = get_in("Coordinate", 0.0) if has_in("Coordinate") else ("float4(inp.UV0.xy,0,0)", 2)
            t, _ = get_in("Time", 0.0) if has_in("Time") else ("View_RealTime.zzzz", 1)
            spd, _ = get_in("Speed", 0.0) if has_in("Speed") else (f"float4({self._f(n.get('sx',0.0))},{self._f(n.get('sy',0.0))},0,0)", 2)
            expr = f"float4(({coord}).xy + ({t}).x * ({spd}).xy, 0.0f, 0.0f)"; ch = 2
        elif c == "UMaterialExpressionReroute":
            expr, ch = get_in("Input", 0.0)
        elif c == "UMaterialExpressionDeriveNormalZ":
            xy, _ = get_in("InXY", 0.0)
            expr = f"float4(({xy}).xy, sqrt(saturate(1.0f - dot(({xy}).xy, ({xy}).xy))), 0.0f)"; ch = 3
        elif c == "UMaterialExpressionInverseLinearInterpolate":
            a, ca = get_in("A", n.get("ca", 0.0))
            b, cb = get_in("B", n.get("cb", 1.0))
            v, cv = get_in("Value", n.get("cv", 0.0))
            ch = max(ca, cb, cv)
            raw_t = f"((({v}) - ({a})) / (({b}) - ({a})))"
            expr = f"saturate({raw_t})" if n.get("clamp", False) else raw_t
        elif c == "UMaterialExpressionSign":
            a, ch = get_in("", 0.0)
            expr = f"sign({a})"
        elif c == "UMaterialExpressionExponential2":
            a, ch = get_in("", 0.0)
            expr = f"exp2({a})"
        elif c == "UMaterialExpressionExponential":
            a, ch = get_in("", 0.0)
            expr = f"exp({a})"
        elif c == "UMaterialExpressionLogarithm":
            a, ch = get_in("", 1.0)
            expr = f"log(max({a}, 1e-12f))"
        elif c == "UMaterialExpressionLogarithm10":
            a, ch = get_in("X", 1.0)
            expr = f"log10(max({a}, 1e-12f))"
        elif c == "UMaterialExpressionArccosine":
            a, ch = get_in("", 0.0)
            expr = f"acos(clamp({a}, -1.0f, 1.0f))"
        elif c == "UMaterialExpressionArccosineFast":
            a, ch = get_in("", 0.0)
            self._uses_acos_fast = True
            expr = f"float4(ue_acosFast({a}.x), ue_acosFast({a}.y), ue_acosFast({a}.z), ue_acosFast({a}.w))"
        elif c == "UMaterialExpressionArctangent2Fast":
            yv, c0 = get_in("Y", 0.0)
            xv, c1 = get_in("X", 1.0)
            ch = max(c0, c1)
            self._uses_atan2_fast = True
            expr = f"float4(ue_atan2Fast({yv}.x, {xv}.x), ue_atan2Fast({yv}.y, {xv}.y), ue_atan2Fast({yv}.z, {xv}.z), ue_atan2Fast({yv}.w, {xv}.w))"
        elif c == "UMaterialExpressionSphereMask":
            av, c0 = get_in("A", 0.0)
            bv, c1 = get_in("B", 0.0)
            rv, _ = get_in("Radius", n.get("rad", 256.0))
            hv, _ = get_in("Hardness", n.get("hard", 100.0) * 0.01)
            vch = max(c0, c1)
            sw = {1: "x", 2: "xy", 3: "xyz"}.get(vch, "xyzw")
            expr = f"saturate((1.0f - length(({av}).{sw} - ({bv}).{sw}) * (1.0f / max(1e-5f, ({rv}).x))) * (1.0f / max(1.0f - ({hv}).x, 1e-5f))).xxxx"
            ch = 1
        elif c == "UMaterialExpressionReflectionVectorWS":
            nrm, _ = get_in("CustomWorldNormal", 0.0) if has_in("CustomWorldNormal") else ("float4(inp.TangZ.xyz,0)", 3)
            nv = f"normalize(({nrm}).xyz)" if n.get("norm", False) else f"({nrm}).xyz"
            expr = f"float4((2.0f * dot({nv}, View_CamDir.xyz) * {nv}) - View_CamDir.xyz, 0.0f)"; ch = 3
        elif c == "UMaterialExpressionDesaturation":
            a, _ = get_in("Input", 0.0)
            lf = n.get("luma", [0.3, 0.59, 0.11])
            l_dot = f"dot(({a}).xyz, float3({self._f(lf[0])},{self._f(lf[1])},{self._f(lf[2])}))"
            if not has_in("Fraction"):
                # UE5 UMaterialExpressionDesaturation::Compile returns scalar Grey (float1) when Fraction is disconnected
                expr = f"{l_dot}.xxxx"; ch = 1
            else:
                fr, _ = get_in("Fraction", 1.0)
                expr = f"float4(lerp(({a}).xyz, {l_dot}.xxx, ({fr}).x), ({a}).w)"; ch = 3
        elif c == "UMaterialExpressionFresnel":
            ex, _ = get_in("ExponentIn", n.get("ce", 5.0))
            f0, _ = get_in("BaseReflectFractionIn", n.get("f0", 0.04))
            nrm, _ = get_in("Normal", 0.0) if has_in("Normal") else ("float4(inp.TangZ.xyz,0)", 3)
            ndv = f"saturate(dot(normalize(({nrm}).xyz), normalize(View_CamDir.xyz)))"
            expr = f"(({f0}).x + (1.0f - ({f0}).x) * pow(max(1.0f - {ndv}, 1e-6f), ({ex}).x)).xxxx"; ch = 1
        elif c == "UMaterialExpressionSaturate":
            a, ch = get_in("", 0.0); expr = f"saturate({a})"
        elif c == "UMaterialExpressionAbs":
            a, ch = get_in("", 0.0); expr = f"abs({a})"
        elif c == "UMaterialExpressionOneMinus":
            a, ch = get_in("", 0.0); expr = f"(1.0f - ({a}))"
        elif c == "UMaterialExpressionConstantBiasScale":
            a, ch = get_in("", 0.0)
            expr = f"((({a}) + {self._f(n.get('bias', 1.0))}) * {self._f(n.get('scale', 0.5))})"
        elif c == "UMaterialExpressionFrac":
            a, ch = get_in("", 0.0); expr = f"frac({a})"
        elif c == "UMaterialExpressionFloor":
            a, ch = get_in("", 0.0); expr = f"floor({a})"
        elif c == "UMaterialExpressionCeil":
            a, ch = get_in("", 0.0); expr = f"ceil({a})"
        elif c == "UMaterialExpressionRound":
            a, ch = get_in("", 0.0); expr = f"round({a})"
        elif c == "UMaterialExpressionTruncate":
            a, ch = get_in("", 0.0); expr = f"trunc({a})"
        elif c == "UMaterialExpressionTruncateLWC":
            a, ch = get_in("", 0.0); expr = a
        elif c == "UMaterialExpressionFmod":
            a, ca = get_in("A", 0.0); b, cb = get_in("B", 1.0)
            ch = max(ca, cb)
            expr = f"fmod({a}, {b})"
        elif c == "UMaterialExpressionStep":
            y, cy = get_in("Y", n.get("cy", 0.0))
            x, cx = get_in("X", n.get("cx", 1.0))
            ch = max(cy, cx)
            expr = f"step({y}, {x})"
        elif c == "UMaterialExpressionSquareRoot":
            a, ch = get_in("", 0.0); expr = f"sqrt(max({a}, 0.0f))"
        elif c == "UMaterialExpressionLogarithm2":
            a, ch = get_in("X", 1.0) if has_in("X") else get_in("", 1.0)
            expr = f"log2(max({a}, 1e-12f))"
        elif c == "UMaterialExpressionSine":
            a, ch = get_in("", 0.0)
            k = 1.0 if abs(n["per"] - 2.0 * math.pi) < 1e-5 else (2.0 * math.pi) / max(1e-6, n["per"])
            expr = f"sin(({a}) * {self._f(k)})"
        elif c == "UMaterialExpressionCosine":
            a, ch = get_in("", 0.0)
            k = 1.0 if abs(n["per"] - 2.0 * math.pi) < 1e-5 else (2.0 * math.pi) / max(1e-6, n["per"])
            expr = f"cos(({a}) * {self._f(k)})"
        elif c == "UMaterialExpressionIf":
            a, _ = get_in("A", 0.0); b, _ = get_in("B", n["cb"])
            gt, ct = get_in("AGreaterThanB", 0.0)
            eq, _ = get_in("AEqualsB", 0.0) if has_in("AEqualsB") else (gt, ct)
            lt, cl = get_in("ALessThanB", 0.0)
            ch = max(ct, cl)
            expr = f"(({a}).x > ({b}).x ? ({gt}) : (({a}).x < ({b}).x ? ({lt}) : ({eq})))"
        elif c == "UMaterialExpressionCustom":
            outtype = int(n.get("outtype", 0))
            ch = min(4, max(1, outtype + 1))
            ret_t = ("float", "float2", "float3", "float4")[ch - 1]
            code = str(n.get("code", "return 0;"))
            params = []
            args = []
            for link in n.get("in", []):
                pname = str(link.get("dst", "")).strip()
                if not pname:
                    continue
                if link["id"] in self.nodes:
                    in_expr, in_ch = self._emit_node(link["id"], link["src"])
                else:
                    in_expr, in_ch = "float4(0.0f,0.0f,0.0f,0.0f)", 1
                in_ch = min(4, max(1, in_ch))
                p_t = ("float", "float2", "float3", "float4")[in_ch - 1]
                p_sw = ("x", "xy", "xyz", "xyzw")[in_ch - 1]
                params.append(f"{p_t} {pname}")
                args.append(f"({in_expr}).{p_sw}")
            fn_name = f"CustomFunc_{nid}"
            self.custom_funcs.append(f"{ret_t} {fn_name}({', '.join(params)}) {{\n{code}\n}}")
            call = f"{fn_name}({', '.join(args)})"
            if ch == 1:
                expr = f"({call}).xxxx"
            elif ch == 2:
                expr = f"float4({call}, 0.0f, 0.0f)"
            elif ch == 3:
                expr = f"float4({call}, 0.0f)"
            else:
                expr = call

        var = f"n_{nid}"
        self.lines.append(f"    float4 {var} = {expr};")
        self.emitted_nodes[nid] = (var, ch)
        return self._slice_expr(var, ch, pin)

    def _emit_prop(self, prop_name: str, default_val: float = 0.0) -> Optional[str]:
        entry = _find_prop(self.props, prop_name)
        if not entry or entry.get("id", -1) not in self.nodes:
            return None
        expr, _ = self._emit_node(entry["id"], entry.get("pin", ""))
        return expr

    def build_vs_hlsl(self) -> Tuple[Optional[str], dict]:
        wpo_entry = _find_prop(self.props, "WorldPositionOffset")
        if wpo_entry is None or wpo_entry.get("id", -1) not in self.nodes:
            return None, {}
        self.emitted_nodes.clear()
        self.emitted_rvts.clear()
        self.custom_funcs.clear()
        self.lines.clear()
        self.active_tex_slots = self.vs_tex_slots
        self.active_param_names = dict(self.mat.get("VsTextureParamNames", {}))
        self.tex_name_to_reg = {}
        for t_reg, t_key in self.active_tex_slots.items():
            self.tex_name_to_reg.setdefault(t_key, t_reg)
        self.next_free_t = 0
        while f"t{self.next_free_t}" in self.active_tex_slots:
            self.next_free_t += 1
        wpo_expr = self._emit_prop("WorldPositionOffset") or "float4(0,0,0,0)"
        cb_count = max(1, len(self.param_cb_slots))
        tex_decls = []
        for t_reg in sorted(self.active_tex_slots.keys(), key=lambda x: int(x[1:]) if x[1:].isdigit() else 99):
            t_idx = int(t_reg[1:]) if t_reg[1:].isdigit() else 0
            tex_decls.append(f"{'Texture3D' if t_reg in self.vol_tex_regs else 'Texture2D'} Tex_{t_reg} : register(t{t_idx});")
        header = [
            "cbuffer ViewCB : register(b0) {",
            "    float4 View_PreViewTranslation;",
            "    float4 View_WorldCameraOrigin;",
            "    float4 View_CamDir;",
            "    float4 View_ViewRectMin;",
            "    float4 View_ViewSizeAndInvSize;",
            "    float4 View_PreExposure;",
            "    float4 View_RealTime;",
            "};",
            "cbuffer PrimCB : register(b1) {",
            "    float4 Prim_ObjPos;",
            "    float4 Prim_Scale;",
            "    float4 Prim_InvScale;",
            "    float4 Prim_L2W0;",
            "    float4 Prim_L2W1;",
            "    float4 Prim_L2W2;",
            "    float4 Prim_W2L0;",
            "    float4 Prim_W2L1;",
            "    float4 Prim_W2L2;",
            "};",
            "cbuffer MaterialCB : register(b2) {",
            f"    float4 MatCB[{cb_count}];",
            "};",
            *tex_decls,
            "SamplerState Samp0 : register(s0);",
            *self.custom_funcs,
            "struct VSInput {",
            "    float4 LocalPos : ATTRIBUTE0;",
            "    float4 TangX : TEXCOORD10;",
            "    float4 TangZ : TEXCOORD11;",
            "    float4 VCol  : COLOR0;",
            "    float4 UV0   : TEXCOORD0;",
            "    float4 UV1   : TEXCOORD1;",
            "    float4 UV2   : TEXCOORD2;",
            "    float4 WorldPos : TEXCOORD9;",
            "    float4 SvPos : SV_Position;",
            "};",
            "struct VSOutput {",
            "    float4 SvPos : SV_Position;",
            "};",
            "static float ue_acosFast(float x) { float ax = abs(x); float s = (((-0.0187293f * ax + 0.0742610f) * ax - 0.2121144f) * ax + 1.5707288f) * sqrt(max(1.0f - ax, 0.0f)); return x >= 0.0f ? s : (3.14159265f - s); }",
            "static float ue_atan2Fast(float y, float x) { float ax = abs(x), ay = abs(y); float t0 = max(ax, ay), t1 = min(ax, ay); float t3 = t0 > 0.0f ? (t1 / t0) : 0.0f; float t4 = t3 * t3; float p = ((0.0872929f * t4 - 0.301895f) * t4 + 1.0f) * t3; p = ay > ax ? (1.57079633f - p) : p; p = x < 0.0f ? (3.14159265f - p) : p; return y < 0.0f ? -p : p; }",
            "VSOutput VSMain(VSInput inp) {",
            "    VSOutput outp;",
        ]
        # Note Texture2D.Sample isn't allowed in VS; convert .Sample -> .SampleLevel(..., 0)
        vs_lines = [ln.replace(".Sample(Samp0,", ".SampleLevel(Samp0,").replace(");", ", 0.0);") if ".Sample(Samp0," in ln else ln for ln in self.lines]
        body = vs_lines + [
            f"    float3 wpos = inp.LocalPos.x * Prim_L2W0.xyz + inp.LocalPos.y * Prim_L2W1.xyz + inp.LocalPos.z * Prim_L2W2.xyz + Prim_ObjPos.xyz;",
            f"    float3 offset = ({wpo_expr}).xyz;",
            "    outp.SvPos = float4(wpos + offset + View_PreViewTranslation.xyz, 1.0);",
            "    return outp;",
            "}",
        ]
        meta = {
            "VsMaterialCbSlot": 2,
            "VsViewCbSlot": 0,
            "EvaluatedCbSlots": self.param_cb_slots,
            "VsTextureSlots": dict(self.active_tex_slots),
            "PsTextureSlots": dict(self.active_tex_slots),
            "Textures": self.mat.get("Textures", {}),
        }
        return "\n".join(header + body), meta

    def build_ps_hlsl(self, has_tc12: bool = False) -> Tuple[str, dict]:
        self.emitted_nodes.clear()
        self.emitted_rvts.clear()
        self.custom_funcs.clear()
        self.lines.clear()
        self.vol_tex_regs.clear()
        self.active_tex_slots = self.ps_tex_slots
        self.active_param_names = dict(self.mat.get("PsTextureParamNames", {}))
        self.tex_name_to_reg = {}
        for t_reg, t_key in self.active_tex_slots.items():
            self.tex_name_to_reg.setdefault(t_key, t_reg)
        self.next_free_t = 0
        while f"t{self.next_free_t}" in self.active_tex_slots:
            self.next_free_t += 1

        bm = str(self.mat.get("BlendMode", ""))
        sm_str = str(self.mat.get("ShadingModel", ""))
        dom = str(self.mat.get("MaterialDomain", ""))
        is_ui = "MD_UI" in dom or "MD_PostProcess" in dom or "MD_LightFunction" in dom
        is_translucent = ("Translucent" in bm or "Additive" in bm or "AlphaComposite" in bm or "Modulate" in bm) and not is_ui
        is_unlit = ("Unlit" in sm_str) or is_ui
        is_masked = "Masked" in bm
        clip_val = float(self.graph.get("OpacityMaskClipValue", self.mat.get("OpacityMaskClipValue", 0.3333)))
        sm_id = UE_SM_ENUM_TO_ID.get(int(self.graph.get("ShadingModel", 1)), 1)

        em_expr = self._emit_prop("EmissiveColor") or "float4(0,0,0,0)"
        bc_expr = self._emit_prop("BaseColor") or "float4(0,0,0,0)"
        met_expr = self._emit_prop("Metallic") or "float4(0,0,0,0)"
        spec_expr = self._emit_prop("Specular") or "float4(0.5f,0.5f,0.5f,0.5f)"
        rough_expr = self._emit_prop("Roughness") or "float4(0.5f,0.5f,0.5f,0.5f)"
        norm_expr = self._emit_prop("Normal") or "float4(0,0,1,0)"
        op_expr = self._emit_prop("Opacity") or "float4(1,1,1,1)"
        opm_expr = self._emit_prop("OpacityMask")
        sm_expr = self._emit_prop("ShadingModel")
        sub_expr = self._emit_prop("SubsurfaceColor")
        cd0_expr = self._emit_prop("CustomData0")
        cd1_expr = self._emit_prop("CustomData1")

        # Declare textures
        tex_decls = []
        for t_reg in sorted(self.active_tex_slots.keys(), key=lambda x: int(x[1:]) if x[1:].isdigit() else 99):
            t_idx = int(t_reg[1:]) if t_reg[1:].isdigit() else 0
            tex_decls.append(f"{'Texture3D' if t_reg in self.vol_tex_regs else 'Texture2D'} Tex_{t_reg} : register(t{t_idx});")

        cb_count = max(1, len(self.param_cb_slots))
        header = [
            "cbuffer ViewCB : register(b0) {",
            "    float4 View_PreViewTranslation;",
            "    float4 View_WorldCameraOrigin;",
            "    float4 View_CamDir;",
            "    float4 View_ViewRectMin;",
            "    float4 View_ViewSizeAndInvSize;",
            "    float4 View_PreExposure;",
            "    float4 View_RealTime;",
            "};",
            "cbuffer PrimCB : register(b1) {",
            "    float4 Prim_ObjPos;",
            "    float4 Prim_Scale;",
            "    float4 Prim_InvScale;",
            "    float4 Prim_L2W0;",
            "    float4 Prim_L2W1;",
            "    float4 Prim_L2W2;",
            "    float4 Prim_W2L0;",
            "    float4 Prim_W2L1;",
            "    float4 Prim_W2L2;",
            "};",
            "cbuffer MaterialCB : register(b2) {",
            f"    float4 MatCB[{cb_count}];",
            "};",
            *tex_decls,
            "SamplerState Samp0 : register(s0);",
            *(["struct _UExWaterView { float4 WaterIndirection[8]; float4 WaterData[16]; };",
               "static _UExWaterView View = { { float4(0,0,4,200), float4(0,0,0,0), float4(0,0,0,0), float4(0,0,0,0), float4(0,0,0,0), float4(0,0,0,0), float4(0,0,0,0), float4(0,0,0,0) },",
               "  { float4(0,1,0,0), float4(1,0,500,12), float4(0,0,0,0), float4(0,1,320,6), float4(0,0,0,0), float4(-0.6,0.8,250,4), float4(0,0,0,0), float4(0.8,-0.6,120,2),",
               "    float4(0,0,0,0), float4(0,0,0,0), float4(0,0,0,0), float4(0,0,0,0), float4(0,0,0,0), float4(0,0,0,0), float4(0,0,0,0), float4(0,0,0,0) } };"]
              if any("View.Water" in fn for fn in self.custom_funcs) else []),
            *self.custom_funcs,
            "struct PSInput {",
            "    float4 TangX : TEXCOORD10;",
            "    float4 TangZ : TEXCOORD11;",
            "    float4 VCol  : COLOR0;",
            "    float4 UV0   : TEXCOORD0;",
            "    float4 UV1   : TEXCOORD1;",
            "    float4 UV2   : TEXCOORD2;",
            "    float4 WorldPos : TEXCOORD9;",
            "    float4 SvPos : SV_Position;",
            "};",
            "struct PSOutput {",
            "    float4 o0 : SV_Target0;",
            "    float4 o1 : SV_Target1;",
            "    float4 o2 : SV_Target2;",
            "    float4 o3 : SV_Target3;",
            "    float4 o4 : SV_Target4;",
            "    float4 o5 : SV_Target5;",
            "};",
            "static float ue_acosFast(float x) { float ax = abs(x); float s = (((-0.0187293f * ax + 0.0742610f) * ax - 0.2121144f) * ax + 1.5707288f) * sqrt(max(1.0f - ax, 0.0f)); return x >= 0.0f ? s : (3.14159265f - s); }",
            "static float ue_atan2Fast(float y, float x) { float ax = abs(x), ay = abs(y); float t0 = max(ax, ay), t1 = min(ax, ay); float t3 = t0 > 0.0f ? (t1 / t0) : 0.0f; float t4 = t3 * t3; float p = ((0.0872929f * t4 - 0.301895f) * t4 + 1.0f) * t3; p = ay > ax ? (1.57079633f - p) : p; p = x < 0.0f ? (3.14159265f - p) : p; return y < 0.0f ? -p : p; }",
            "PSOutput PSMain(PSInput inp) {",
            "    PSOutput outp;",
            "    outp.o0 = 0; outp.o1 = 0; outp.o2 = 0; outp.o3 = 0; outp.o4 = 0; outp.o5 = 0;",
        ]
        body = list(self.lines)
        if is_masked and opm_expr is not None:
            body.append(f"    clip(({opm_expr}).x - {self._f(clip_val)});")

        if "MD_LightFunction" in dom:
            body.append(f"    float lf_lum = dot(max(({em_expr}).xyz, 0.0f), float3(0.3333f, 0.3333f, 0.3333f));")
            body.append("    float lf_s = sqrt(max(lf_lum, 0.0f));")
            body.append("    outp.o0 = float4(lf_s, lf_s, lf_s, lf_s);")
        elif is_unlit:
            if is_ui and _find_prop(self.props, "EmissiveColor") is None:
                body.append(f"    outp.o0 = float4(({bc_expr}).xyz, ({op_expr}).x);")
            elif "Additive" in bm:
                body.append(f"    outp.o0 = float4(({em_expr}).xyz * ({op_expr}).x, 0.0f);")
            else:
                body.append(f"    outp.o0 = float4(({em_expr}).xyz, ({op_expr}).x);")
        elif is_translucent:
            if "Additive" in bm:
                if "MD_Surface" in dom and has_tc12:
                    body.append(f"    float3 tr_lit = max(({em_expr}).xyz, 0.0f) + ({bc_expr}).xyz * inp.UV0.xxx * 0.886228f;")
                    body.append(f"    outp.o0 = float4(tr_lit * ({op_expr}).x * View_PreExposure.y, 0.0f);")
                else:
                    body.append(f"    outp.o0 = float4(({em_expr}).xyz * ({op_expr}).x, 0.0f);")
            elif "MD_Surface" in dom and has_tc12:
                # TBasePassPS Translucent+DefaultLit+PerVertex adds indirect diffuse irradiance (v4=TEXCOORD12=u * SHBand0 0.886228)
                body.append(f"    float3 tr_lit = max(({em_expr}).xyz, 0.0f) + ({bc_expr}).xyz * inp.UV0.xxx * 0.886228f;")
                body.append(f"    outp.o0 = float4(tr_lit * View_PreExposure.y, ({op_expr}).x);")
            else:
                body.append(f"    outp.o0 = float4(({em_expr}).xyz, ({op_expr}).x);")
        else:
            body.append(f"    outp.o0 = float4(max(({em_expr}).xyz, 0.0f) * View_PreExposure.y, 0.0f);")
            body.append(f"    float3 n_ws = normalize(({norm_expr}).xyz);")
            body.append("    outp.o1 = float4(n_ws * 0.5f + 0.5f, 1.0f);")
            if sm_expr is not None:
                body.append(f"    float sm_f = round(({sm_expr}).x);")
                body.append("    float sm_enc = (sm_f + 32.0f) / 255.0f;")
            else:
                body.append(f"    float sm_enc = {self._f((sm_id + 32) / 255.0)};")
            body.append(f"    outp.o2 = float4(saturate(({met_expr}).x), saturate(({spec_expr}).x), saturate(({rough_expr}).x), sm_enc);")
            body.append(f"    outp.o3 = float4(saturate(({bc_expr}).xyz), 1.0f);")
            if cd0_expr is not None or cd1_expr is not None:
                c0 = cd0_expr or "float4(0,0,0,0)"
                c1 = cd1_expr or "float4(0,0,0,0)"
                if "ClearCoat" in sm_str:
                    body.append(f"    outp.o5 = float4(saturate(({c0}).x), saturate(({c1}).x), 0.0f, 0.0f);")
                elif "Cloth" in sm_str:
                    sub_v = f"sqrt(saturate(({sub_expr}).xyz))" if sub_expr is not None else "float3(0,0,0)"
                    body.append(f"    outp.o5 = float4({sub_v}, saturate(({c0}).x));")
                elif "Eye" in sm_str:
                    body.append(f"    outp.o5 = float4(0.0f, 0.0f, 0.0f, 1.0f - saturate(({c0}).x));")
                elif sm_expr is not None:
                    sub_v = f"sqrt(saturate(({sub_expr}).xyz))" if sub_expr is not None else "float3(0,0,0)"
                    sub_x = f"sqrt(saturate(({sub_expr}).x))" if sub_expr is not None else "0.0f"
                    body.append(f"    outp.o5 = (abs(sm_f - 4.0f) < 0.5f) ? float4(saturate(({c0}).x), saturate(({c1}).x), 0.0f, 0.0f) : ((abs(sm_f - 8.0f) < 0.5f) ? float4({sub_v}, saturate(({c0}).x)) : ((abs(sm_f - 2.0f) < 0.5f || abs(sm_f - 3.0f) < 0.5f || abs(sm_f - 6.0f) < 0.5f) ? float4({sub_v}, ({op_expr}).x) : ((abs(sm_f - 5.0f) < 0.5f) ? float4({sub_x}, 0.0f, 0.0f, ({op_expr}).x) : float4(0.0f, 0.0f, 0.0f, 0.0f))));")
                else:
                    body.append(f"    outp.o5 = float4(({c0}).xyz, ({c1}).x);")
            elif sub_expr is not None:
                if sm_expr is not None:
                    body.append(f"    outp.o5 = (abs(sm_f - 2.0f) < 0.5f || abs(sm_f - 3.0f) < 0.5f || abs(sm_f - 6.0f) < 0.5f || abs(sm_f - 8.0f) < 0.5f) ? float4(sqrt(saturate(({sub_expr}).xyz)), ({op_expr}).x) : ((abs(sm_f - 5.0f) < 0.5f) ? float4(sqrt(saturate(({sub_expr}).x)), 0.0f, 0.0f, ({op_expr}).x) : float4(0.0f, 0.0f, 0.0f, 0.0f));")
                else:
                    body.append(f"    outp.o5 = float4(sqrt(saturate(({sub_expr}).xyz)), ({op_expr}).x);")
        body.append("    return outp;")
        body.append("}")

        meta = {
            "PsMaterialCbSlot": 2,
            "PsViewCbSlot": 0,
            "EvaluatedCbSlots": self.param_cb_slots,
            "PsTextureSlots": dict(self.active_tex_slots),
            "BlendMode": bm,
            "ShadingModel": sm_str,
            "MaterialDomain": dom,
            "Textures": self.mat.get("Textures", {}),
        }
        return "\n".join(header + body), meta


def make_fxc_env(pak_env: dict, fxc_mat: dict, fxc_sig: dict) -> dict:
    """Builds matching DxbcVM environment for FXC-compiled HLSL CB layout."""
    wpos = pak_env["wpos"]
    cam = pak_env["cam"]
    opos = pak_env["obj_pos"]
    oscale = pak_env["obj_scale"]
    u, v = pak_env["uv0"]
    pre_view = pak_env["view_cb"][70][:3]
    twpos = [wpos[i] + pre_view[i] for i in range(3)]
    wcam = [wpos[i] + cam[i] * 200.0 for i in range(3)]

    inputs = {}
    for reg, (sem, idx) in fxc_sig.items():
        if sem == "TEXCOORD" and idx == 10: inputs[reg] = [1.0, 0.0, 0.0, 0.0]
        elif sem == "TEXCOORD" and idx == 11: inputs[reg] = [0.0, 0.0, 1.0, 1.0]
        elif sem == "COLOR" and idx == 0: inputs[reg] = pak_env["vcol"]
        elif sem == "TEXCOORD" and idx == 0: inputs[reg] = [u, v, 0.0, 0.0]
        elif sem == "TEXCOORD" and idx == 1: inputs[reg] = [u * 0.5, v * 0.5, 0.0, 0.0]
        elif sem == "TEXCOORD" and idx == 2: inputs[reg] = [u * 0.25, v * 0.25, 0.0, 0.0]
        elif sem == "TEXCOORD" and idx == 9: inputs[reg] = wpos + [1.0]
        elif sem == "SV_Position":
            dom = str(fxc_mat.get("MaterialDomain", ""))
            if "MD_PostProcess" in dom or "MD_DeferredDecal" in dom:
                inputs[reg] = [math.floor(u * 1920.0) + 0.5, math.floor(v * 1080.0) + 0.5, 0.0, 1.0]
            else:
                inputs[reg] = twpos + [1.0]
        else: inputs[reg] = [0.0, 0.0, 0.0, 1.0]

    # Match FxcHlslSynthesizer ViewCB & PrimCB order
    view_cb = {
        0: pre_view + [0.0],
        1: wcam + [1.0],
        2: cam + [0.0],
        3: [0.0, 0.0, 1920.0, 1080.0],
        4: [1920.0, 1080.0, 1.0 / 1920.0, 1.0 / 1080.0],
        5: [1.0, 1.0, 1.0, 1.0],
        6: [0.0, 0.0, pak_env["time"], pak_env["time"]],
    }
    return {
        "inputs": inputs,
        "view_cb": view_cb,
        "obj_pos": opos,
        "obj_scale": oscale,
        "sample_fn": pak_env["sample_fn"],
        "wpos": wpos,
        "cam": cam,
        "time": pak_env["time"],
        "vcol": pak_env["vcol"],
        "uv0": pak_env["uv0"],
        "uv2": pak_env["uv2"],
        "uv4": pak_env["uv4"],
    }


_DXBC_DCL_OPCODES = (
    set(range(0x58, 0x6B))
    | set(range(0x8E, 0x9F))
    | set(range(0xA0, 0xAC))
    | {0xB1, 0xB2, 0xB3, 0xB4, 0xB5, 0xB8, 0xB9, 0xBA}
)
_LIT_CALL_RE = re.compile(r'l\(([^)]+)\)')


def _parse_shex_operand(dw: Tuple[int, ...], p: int) -> Tuple[int, List[Tuple[int, ...]]]:
    """Decode one D3D10/11 tokenized operand and collect any immediate32 payloads."""
    tok0 = dw[p]
    p += 1
    ext = (tok0 >> 31) & 1
    while ext and p < len(dw):
        et = dw[p]
        p += 1
        ext = (et >> 31) & 1
    num_comp = tok0 & 0x3
    op_type = (tok0 >> 12) & 0xFF
    idx_dim = (tok0 >> 20) & 0x3
    imms: List[Tuple[int, ...]] = []
    if op_type == 4:  # IMMEDIATE32
        cnt = 1 if num_comp == 1 else (4 if num_comp == 2 else 0)
        imms.append(dw[p : p + cnt])
        p += cnt
    elif op_type == 5:  # IMMEDIATE64
        p += 2 if num_comp == 1 else (8 if num_comp == 2 else 0)
    for d in range(idx_dim):
        rep = (tok0 >> (22 + 3 * d)) & 0x7
        if rep == 0:
            p += 1
        elif rep == 1:
            p += 2
        elif rep in (2, 3, 4):
            if rep == 3:
                p += 1
            elif rep == 4:
                p += 2
            p, sub_imms = _parse_shex_operand(dw, p)
            imms.extend(sub_imms)
    return p, imms


def _extract_dxbc_inst_imms(dxbc_bytes: bytes) -> List[List[Tuple[int, ...]]]:
    """Extract per-instruction immediate32 words in execution order from DXBC SHEX/SHDR."""
    if len(dxbc_bytes) < 32 or dxbc_bytes[:4] != b"DXBC":
        return []
    chunk_cnt, = struct.unpack_from("<I", dxbc_bytes, 28)
    offs = struct.unpack_from(f"<{chunk_cnt}I", dxbc_bytes, 32)
    shex = None
    for off in offs:
        cname, csize = struct.unpack_from("<4sI", dxbc_bytes, off)
        if cname in (b"SHEX", b"SHDR"):
            shex = dxbc_bytes[off + 8 : off + 8 + csize]
            break
    if not shex or len(shex) < 8:
        return []
    dwords = struct.unpack_from(f"<{len(shex) // 4}I", shex, 0)
    total_dwords = min(len(dwords), dwords[1])
    i = 2
    out: List[List[Tuple[int, ...]]] = []
    while i < total_dwords:
        tok0 = dwords[i]
        op = tok0 & 0x7FF
        if op == 0x100:  # CUSTOMDATA
            clen = dwords[i + 1] if i + 1 < total_dwords else 0
            if clen <= 0:
                break
            i += clen
            continue
        ilen = (tok0 >> 24) & 0x7F
        if ilen <= 0:
            break
        idw = dwords[i : i + ilen]
        i += ilen
        if op in _DXBC_DCL_OPCODES:
            continue
        p = 1
        ext = (tok0 >> 31) & 1
        while ext and p < len(idw):
            et = idw[p]
            p += 1
            ext = (et >> 31) & 1
        inst_imms: List[Tuple[int, ...]] = []
        while p < len(idw):
            p, im = _parse_shex_operand(idw, p)
            inst_imms.extend(im)
        out.append(inst_imms)
    return out


def _restore_fc_exact_floats(dxbc_bytes: bytes, fc_asm: str) -> str:
    """Replace FXC /Fc 6-digit float literals with exact 32-bit floats from compiled DXBC."""
    inst_imms = _extract_dxbc_inst_imms(dxbc_bytes)
    if not inst_imms:
        return fc_asm
    lines = fc_asm.splitlines()
    exec_idxs: List[int] = []
    in_icb = False
    for idx, ln in enumerate(lines):
        s = ln.strip()
        if not s or s.startswith("//"):
            continue
        if in_icb:
            if s.startswith("}"):
                in_icb = False
            continue
        if s.startswith("dcl_immediateConstantBuffer"):
            in_icb = "{" in s and "}" not in s
            continue
        if s.startswith(("vs_", "ps_", "cs_", "gs_", "hs_", "ds_", "dcl_")):
            continue
        exec_idxs.append(idx)
    if len(exec_idxs) != len(inst_imms):
        return fc_asm
    for line_idx, imm_list in zip(exec_idxs, inst_imms):
        ln = lines[line_idx]
        code_part, sep, comment_part = ln.partition("//")
        matches = list(_LIT_CALL_RE.finditer(code_part))
        if not matches or len(matches) != len(imm_list):
            continue
        new_parts: List[str] = []
        last = 0
        for m, words in zip(matches, imm_list):
            new_parts.append(code_part[last : m.start()])
            toks = [t.strip() for t in m.group(1).split(",")]
            if len(toks) == len(words):
                new_toks: List[str] = []
                for tok, w in zip(toks, words):
                    if "." in tok or "e" in tok.lower():
                        fv = struct.unpack("<f", struct.pack("<I", w))[0]
                        if math.isfinite(fv):
                            rep = repr(fv)
                            if "." not in rep and "e" not in rep.lower():
                                rep += ".0"
                            new_toks.append(rep)
                            continue
                    new_toks.append(tok)
                new_parts.append("l(" + ", ".join(new_toks) + ")")
            else:
                new_parts.append(m.group(0))
            last = m.end()
        new_parts.append(code_part[last:])
        lines[line_idx] = "".join(new_parts) + (sep + comment_part if sep else "")
    return "\n".join(lines)


def _compile_fxc_asm(hlsl_src: str, profile: str, entry: str, fxc_path: str) -> str:
    with tempfile.TemporaryDirectory() as td:
        in_p = os.path.join(td, "shader.hlsl")
        fc_p = os.path.join(td, "shader.asm")
        obj_p = os.path.join(td, "shader.dxbc")
        with open(in_p, "w", encoding="utf-8") as f:
            f.write(hlsl_src)
        proc = subprocess.run(
            [fxc_path, "/nologo", "/Gis", f"/T{profile}", f"/E{entry}", f"/Fc{fc_p}", f"/Fo{obj_p}", in_p],
            capture_output=True, text=True,
        )
        if proc.returncode != 0 or not os.path.exists(fc_p):
            raise RuntimeError(f"FXC failed ({profile}):\n{proc.stderr}\n{proc.stdout}")
        fc_txt = open(fc_p, encoding="utf-8", errors="ignore").read()
        if os.path.exists(obj_p):
            fc_txt = _restore_fc_exact_floats(open(obj_p, "rb").read(), fc_txt)
        return fc_txt


def _apply_view_cb_remap(asm_text: str, view_slot: int, remap: Optional[dict], eng_ver: str = "") -> str:
    if not remap or view_slot < 0 or not asm_text:
        return asm_text
    eff_remap = remap
    if "2097152.000000" in asm_text:
        # LWC ViewTilePosition (cb[60] UE5.0, cb[64] UE5.1, cb[125] UE5.7+) is a tile offset (0 here),
        # never PreViewTranslation (70) or WorldCameraOrigin (67).
        eff_remap = {k: v for k, v in remap.items() if not (k in ("60", "64", "125") and v in (67, 70))}
    ev = eng_ver.upper()
    def _sub(m):
        old_s = m.group(1)
        new_i = eff_remap.get(old_s, old_s)
        sw = m.group(2) or ""
        if sw:
            old_i = int(old_s)
            ni = int(new_i)
            y_to_z = (ev == "GAME_UE5_0" and ((old_i == 130 and ni == 135) or (old_i == 137 and ni == 142))) or (ev == "GAME_UE5_1" and old_i == 143 and ni == 142)
            if y_to_z:
                sw = "." + "".join("z" if ch == "y" else ch for ch in sw[1:])
        return f"cb{view_slot}[{new_i}]{sw}"
    pat = re.compile(rf"\bcb{view_slot}\[(\d+)\](\.[xyzw]+)?")
    return pat.sub(_sub, asm_text)


def compare_offline_fxc(d: str, exe_path: str = DEFAULT_TRANSLATOR, fxc_path: str = DEFAULT_FXC, verbose: bool = True) -> Tuple[float, str]:
    asm_path = os.path.join(d, "pixel_shader.asm")
    mat_path = os.path.join(d, "material.json")
    if not os.path.exists(asm_path) or not os.path.exists(mat_path):
        return -1.0, ""
    mat = json.load(open(mat_path, encoding="utf-8"))
    raw_pak_asm = open(asm_path, encoding="utf-8", errors="ignore").read()
    remap = dict(mat["ViewCbRemap"]) if mat.get("ViewCbRemap") else None
    if remap and remap.get("139") == 140 and remap.get("141") == 142 and "140" not in remap:
        remap["140"] = 141
    elif str(mat.get("EngineVersion", "")) in ("GAME_UE5_7", "GAME_UE5_8"):
        remap = dict(remap) if remap else {}
        for k_s, v_i in (("77", 62), ("82", 65), ("89", 70), ("126", 67), ("156", 132), ("157", 133), ("178", 152)):
            remap.setdefault(k_s, v_i)
    elif (not remap or remap.get("129") == 134) and str(mat.get("EngineVersion", "")) == "GAME_UE4_23":
        remap = {
            "40": 44, "41": 45, "42": 46, "43": 47,
            "59": 67, "60": 67, "62": 70,
            "121": 129, "122": 130,
            "126": 136, "127": 137, "128": 138,
            "129": 139, "130": 140, "131": 141,
            "132": 142, "133": 143, "134": 144, "135": 145,
        }
    eng_ver = str(mat.get("EngineVersion", ""))
    if remap:
        if eng_ver.upper() == "GAME_UE5_0":
            for k, v in (("68", 66), ("127", 132), ("151", 183)):
                remap.setdefault(k, v)
        elif eng_ver.upper() in ("GAME_UE5_7", "GAME_UE5_8"):
            for k, v in (("82", 65), ("89", 70), ("126", 67), ("156", 132), ("157", 133), ("178", 152)):
                remap.setdefault(k, v)
    pak_asm_remapped = _apply_view_cb_remap(raw_pak_asm, int(mat.get("PsViewCbSlot", -1)), remap, eng_ver)
    pak_lines = pak_asm_remapped.splitlines()
    pak_sig, pak_insts, pak_icb = parse_asm(pak_lines, return_icb=True)
    pak_vm = DxbcVM(mat, pak_sig, pak_insts, icb_rows=pak_icb)
    if remap and mat.get("VertexShaderAsm"):
        mat = dict(mat)
        mat["VertexShaderAsm"] = _apply_view_cb_remap(mat["VertexShaderAsm"], int(mat.get("VsViewCbSlot", -1)), remap, eng_ver)

    with tempfile.NamedTemporaryFile(suffix=".json", delete=False) as tf:
        tmp_json = tf.name
    try:
        subprocess.run([exe_path, d, "--dump-json", tmp_json], capture_output=True)
        if not os.path.exists(tmp_json) or os.path.getsize(tmp_json) == 0:
            return 999.0, "verify_translator failed"
        graph = json.load(open(tmp_json, encoding="utf-8"))
    finally:
        if os.path.exists(tmp_json):
            os.remove(tmp_json)

    has_tc12 = any(sem == "TEXCOORD" and idx == 12 for sem, idx in pak_sig.values())
    synth = FxcHlslSynthesizer(graph, mat)
    hlsl_src, fxc_meta = synth.build_ps_hlsl(has_tc12=has_tc12)
    fxc_asm = _compile_fxc_asm(hlsl_src, "ps_5_0", "PSMain", fxc_path)
    fxc_sig, fxc_insts, fxc_icb = parse_asm(fxc_asm.splitlines(), return_icb=True)
    fxc_vm = DxbcVM(fxc_meta, fxc_sig, fxc_insts, icb_rows=fxc_icb)

    vs_hlsl, vs_meta = synth.build_vs_hlsl()
    fxc_vs_vm = None
    fxc_vs_sv = "o0"
    fxc_vs_sig = {}
    if vs_hlsl:
        vs_asm = _compile_fxc_asm(vs_hlsl, "vs_5_0", "VSMain", fxc_path)
        fxc_vs_sig, fxc_vs_insts, fxc_vs_icb = parse_asm(vs_asm.splitlines(), return_icb=True)
        fxc_vs_vm = DxbcVM(vs_meta, fxc_vs_sig, fxc_vs_insts, is_vs=True, icb_rows=fxc_vs_icb)
        for ln in vs_asm.splitlines():
            if ln.strip().startswith("dcl_output_siv") and "position" in ln:
                fxc_vs_sv = ln.strip().split()[1].split(".")[0].split(",")[0]
                break

    from verify_material import eval_vs_wpo

    bm = str(mat.get("BlendMode", ""))
    sm = str(mat.get("ShadingModel", ""))
    dom = str(mat.get("MaterialDomain", ""))
    is_ui = "MD_UI" in dom or "MD_PostProcess" in dom or "MD_LightFunction" in dom
    is_translucent = ("Translucent" in bm or "Additive" in bm or "AlphaComposite" in bm or "Modulate" in bm) and not is_ui
    is_unlit = ("Unlit" in sm) or is_ui
    is_masked = "Masked" in bm
    is_rvt_out = str(mat.get("PsShaderType", "")).startswith("TVirtualTexturePSBaseColorNormalSpecular")
    is_gbuffer = not is_translucent and not is_unlit and not is_rvt_out

    max_err = 0.0
    worst = ""

    def rec(tag: str, a: float, b: float, sidx: int):
        nonlocal max_err, worst
        e = _rel_diff(a, b)
        if e > max_err:
            max_err = e
            worst = f"{tag}@s{sidx}: PAK_DXBC={a:.4f} FXC_DXBC={b:.4f}"

    pak_tex_map = dict(mat.get("PsTextureSlots", {}))
    pak_scene_tex = _detect_scene_textures(
        pak_asm_remapped, int(mat.get("PsViewCbSlot", 0)), 65, (66,), 135, set(pak_tex_map.keys())
    )
    for k_s, v_s in pak_scene_tex.items():
        pak_tex_map.setdefault(k_s, v_s)
    loose_inputs = [r for r in mat.get("PsLooseTextureRegs", []) if r not in pak_tex_map]
    if loose_inputs:
        pak_tex_map.setdefault(loose_inputs[0], "__SceneColorTexture__")
    fxc_tex_map = dict(fxc_meta.get("PsTextureSlots", {}))
    for k_s, v_s in pak_tex_map.items():
        if str(v_s).startswith("__Scene"):
            fxc_tex_map[k_s] = v_s
    clamp_names = {"__SceneDepthTexture__", "__SceneColorTexture__", "__SceneWorldNormal__"}
    for t_slot, sampler_src in mat.get("PsTextureSamplerSources", {}).items():
        if "Clamp" in str(sampler_src):
            t_name = pak_tex_map.get(t_slot, "")
            if t_name:
                clamp_names.add(t_name)

    water = re.search(r'ld_structured_indexable.*?, (t\d+)\.xyzx\s+ftoi .*\s+iadd .*l\(2, 4, 6, 0\)\s+ld_structured_indexable.*?, (t\d+)\.xyzw', pak_asm_remapped)
    waves = [[1., 0., 500., 12.], [0., 1., 320., 6.], [-0.6, 0.8, 250., 4.], [0.8, -0.6, 120., 2.]]
    for idx, pak_env in enumerate(make_test_envs(mat, pak_sig)):
        pak_run_env = dict(pak_env)
        if "MD_PostProcess" in dom and int(mat.get("PsMaterialCbSlot", -1)) != 0 and int(mat.get("PsViewCbSlot", 0)) != 0:
            pak_run_env["extra_cbs"] = dict(pak_run_env.get("extra_cbs", {}))
            pak_run_env["extra_cbs"]["cb0"] = {
                4: [0.0, 0.0, 1.0, 1.0], 5: [1.0, 1.0, 1.0, 1.0], 6: [0.0, 0.0, 1.0, 1.0],
                37: [RawU32(0), RawU32(0), RawU32(1920), RawU32(1080)],
                38: [1920.0, 1080.0, 1.0 / 1920.0, 1.0 / 1080.0],
            }
        elif "MD_LightFunction" in dom and int(mat.get("PsMaterialCbSlot", -1)) != 0 and int(mat.get("PsViewCbSlot", 0)) != 0:
            pak_run_env["extra_cbs"] = dict(pak_run_env.get("extra_cbs", {}))
            pak_run_env["extra_cbs"]["cb0"] = {
                0: [1.0, 1.0, 0.0, 0.0],
                1: [1.0, 1.0, 0.0, 0.0],
                2: [0.0, 1.0, 0.0, 0.0],
                3: [0.0, 0.0, 1.0, 0.0],
                4: [0.0, 0.0, 0.0, 1.0],
                5: [1e6, 0.0, 1.0, 0.0],
                6: [0.0, 0.0, 1.0 / 1920.0, 0.0],
                7: [0.0, 1.0 / 1080.0, 0.0, 0.0],
                8: [0.0, 0.0, 0.0, 0.0],
                9: [0.0, 0.0, 0.0, 1.0],
                10: [1e6, 0.0, 1.0, 0.0],
            }
            pv = pak_run_env["view_cb"][70]
            wp = pak_run_env["wpos"]
            vcb_lf = dict(pak_run_env["view_cb"])
            vcb_lf[44] = [0.0, 0.0, 0.0, 0.0]
            vcb_lf[45] = [0.0, 0.0, 0.0, 0.0]
            vcb_lf[46] = [0.0, 0.0, 0.0, 0.0]
            vcb_lf[47] = [wp[0] + pv[0], wp[1] + pv[1], wp[2] + pv[2], 1.0]
            pak_run_env["view_cb"] = vcb_lf
        elif "MD_DeferredDecal" in dom and int(mat.get("PsMaterialCbSlot", -1)) != 0 and int(mat.get("PsViewCbSlot", 0)) != 0:
            pak_run_env["extra_cbs"] = dict(pak_run_env.get("extra_cbs", {}))
            if "cb0[14]" in pak_asm_remapped:
                pak_run_env["extra_cbs"]["cb0"] = {
                    0: [0.0, 0.0, 0.0, 0.0],
                    1: [0.0, 0.0, 2.0 / 1920.0, 0.0], 2: [0.0, 2.0 / 1080.0, 0.0, 0.0],
                    3: [0.0, 0.0, 0.0, 0.0], 4: [0.0, -1.0, -1.0, 1.0],
                    5: [1.0, 0.0, 0.0, 0.0], 6: [0.0, 1.0, 0.0, 0.0], 7: [0.0, 0.0, 1.0, 0.0],
                    13: [1.0, 1.0, 0.0, 0.0],
                    14: [1.0, 1.0, 0.0, 0.0],
                }
            else:
                pak_run_env["extra_cbs"]["cb0"] = {
                    0: [0.0, 0.0, 2.0 / 1920.0, 0.0], 1: [0.0, 2.0 / 1080.0, 0.0, 0.0],
                    2: [0.0, 0.0, 0.0, 0.0], 3: [0.0, -1.0, -1.0, 1.0],
                    4: [1.0, 0.0, 0.0, 0.0], 5: [0.0, 1.0, 0.0, 0.0], 6: [0.0, 0.0, 1.0, 0.0],
                    13: [1.0, 1.0, 0.0, 0.0],
                    14: [1.0, 1.0, 0.0, 0.0],
                }
        if water:
            pak_run_env["struct_buffers"] = {water[1]: {0: [0., 4., 200., 0.]}, water[2]: {2*i: w for i, w in enumerate(waves)}}
        if is_rvt_out and "view_cb" in pak_run_env:
            vcb = dict(pak_run_env["view_cb"])
            vcb[223] = [1.0, 1.0, 1.0, 1.0]
            vcb[225] = [0.0, 0.0, 0.0, 0.0]
            pak_run_env["view_cb"] = vcb
        pak_run_env["sample_fn"] = _make_wrapped_sample_fn(pak_env["sample_fn"], pak_tex_map, clamp_names, False, mat.get("Textures"))
        p_out = pak_vm.run(pak_run_env)
        # Ensure FXC PrimCB reads ObjPos=b1[0], Scale=b1[1], InvScale=b1[2] via custom view_cb trick:
        # Actually use DxbcVM directly with cb1 overridden through mpc_cbs slot trick:
        fxc_env = make_fxc_env(pak_env, fxc_meta, fxc_sig)
        fxc_env["sample_fn"] = _make_wrapped_sample_fn(pak_env["sample_fn"], fxc_tex_map, clamp_names, False, mat.get("Textures"))
        sc = pak_env["obj_scale"]
        isc = [1.0 / sc[c] for c in range(3)]
        l2w = pak_env.get("l2w") or [[sc[0], 0.0, 0.0], [0.0, sc[1], 0.0], [0.0, 0.0, sc[2]]]
        w2l = pak_env.get("w2l") or [[isc[0], 0.0, 0.0], [0.0, isc[1], 0.0], [0.0, 0.0, isc[2]]]
        prim_cb = [
            pak_env["obj_pos"] + [1.0],
            sc + [0.0],
            isc + [0.0],
            l2w[0] + [0.0], l2w[1] + [0.0], l2w[2] + [0.0],
            w2l[0] + [0.0], w2l[1] + [0.0], w2l[2] + [0.0],
        ]
        fxc_vm.mpc_cbs["cb1"] = prim_cb
        f_out = fxc_vm.run(fxc_env)

        if is_rvt_out:
            pa = max(p_out.get("o0", [0,0,0,1])[3], 1e-4)
            inv_a = (1.0 / pa) if abs(p_out.get("o0", [0,0,0,1])[3] - 1.0) > 1e-4 else 1.0
            for c in range(3):
                rec(f"RVT_BaseColor[{c}]", p_out.get("o0", [0]*4)[c] * inv_a, f_out.get("o3", [0]*4)[c], idx)
            rec("RVT_Specular", p_out.get("o2", [0]*4)[0] * inv_a, f_out.get("o2", [0]*4)[1], idx)
            rec("RVT_Roughness", p_out.get("o2", [0]*4)[1] * inv_a, f_out.get("o2", [0]*4)[2], idx)
            po1 = p_out.get("o1", [0]*4)
            po2 = p_out.get("o2", [0]*4)
            p_nrm = [(po1[0] * inv_a) * (255.0 / 127.0) - 1.0, (po1[1] * inv_a) * (255.0 / 127.0) - 1.0, (po2[2] * inv_a) * (255.0 / 127.0) - 1.0]
            fo1 = f_out.get("o1", [0]*4)
            f_nrm = [fo1[c] * 2.0 - 1.0 for c in range(3)]
            for c in range(3):
                rec(f"RVT_Normal[{c}]", p_nrm[c], f_nrm[c], idx)
        elif "SingleLayerWater" not in sm:
            for c in range(3):
                rec(f"o0[{c}]", p_out.get("o0", [0]*4)[c], f_out.get("o0", [0]*4)[c], idx)
        if is_translucent and not is_ui and "Additive" not in bm:
            rec("o0[3]", p_out.get("o0", [0]*4)[3], f_out.get("o0", [0]*4)[3], idx)
        if is_masked:
            pd = 1.0 if p_out.get("_discarded", [0.0])[0] > 0.5 else 0.0
            fd = 1.0 if f_out.get("_discarded", [0.0])[0] > 0.5 else 0.0
            if pd != fd:
                rec("ClipMask", pd, fd, idx)
        if is_gbuffer:
            if "o3" in p_out:
                for c in range(3):
                    rec(f"o3_BaseColor[{c}]", p_out["o3"][c], f_out.get("o3", [0]*4)[c], idx)
            if "o2" in p_out:
                props = graph.get("Props", {})
                if _find_prop(props, "Metallic"):
                    rec("o2_Metallic", p_out["o2"][0], f_out.get("o2", [0]*4)[0], idx)
                if _find_prop(props, "Specular"):
                    rec("o2_Specular", p_out["o2"][1], f_out.get("o2", [0]*4)[1], idx)
                if _find_prop(props, "Roughness"):
                    rec("o2_Roughness", p_out["o2"][2], f_out.get("o2", [0]*4)[2], idx)
                if "FromMaterialExpression" in sm:
                    # Compare ShadingModelID (lower 4 bits), independent of UE-version selective-output mask bits (0x00/0x20/0x30) and UE 5.1+ +.5 offset
                    p_sm = float(int(math.floor(p_out["o2"][3] * 255.0 + 0.05)) & 0x0F)
                    f_sm = float(int(math.floor(f_out.get("o2", [0]*4)[3] * 255.0 + 0.05)) & 0x0F)
                    rec("o2_ShadingModel", p_sm, f_sm, idx)
            if "o1" in p_out and _find_prop(graph.get("Props", {}), "Normal"):
                for c in range(3):
                    rec(f"o1_Normal[{c}]", p_out["o1"][c], f_out.get("o1", [0]*4)[c], idx)
            if "o5" in p_out and ("FromMaterialExpression" in sm or _find_prop(graph.get("Props", {}), "CustomData0") or _find_prop(graph.get("Props", {}), "SubsurfaceColor")):
                for c in range(4):
                    rec(f"o5_CustomData[{c}]", p_out["o5"][c], f_out.get("o5", [0]*4)[c], idx)
        pak_wpo = None
        vs_clamp = set(clamp_names)
        if "MD_UI" not in dom and "MD_PostProcess" not in dom and "MD_LightFunction" not in dom:
            pak_vs_env = dict(pak_env)
            pak_vs_slots = dict(mat.get("VsTextureSlots", {}))
            for t_slot, sampler_src in mat.get("VsTextureSamplerSources", {}).items():
                if "Clamp" in str(sampler_src):
                    t_name = pak_vs_slots.get(t_slot, "")
                    if t_name:
                        vs_clamp.add(t_name)
            pak_vs_env["sample_fn"] = _make_wrapped_sample_fn(pak_env["sample_fn"], pak_vs_slots, vs_clamp, True)
            pak_wpo = eval_vs_wpo(mat, pak_vs_env)
        if fxc_vs_vm is not None or (pak_wpo is not None and any(abs(v) > 1e-3 for v in pak_wpo)):
            pw = pak_wpo if pak_wpo is not None else [0.0, 0.0, 0.0]
            if fxc_vs_vm is None:
                for c in range(3):
                    rec(f"WPO[{c}]", pw[c], 0.0, idx)
            else:
                v_env = make_fxc_env(pak_env, vs_meta, fxc_vs_sig)
                v_env["sample_fn"] = _make_wrapped_sample_fn(pak_env["sample_fn"], vs_meta["VsTextureSlots"], vs_clamp, True)
                rel = [pak_env["wpos"][c] - pak_env["obj_pos"][c] for c in range(3)]
                local_pos = [rel[0] * w2l[0][c] + rel[1] * w2l[1][c] + rel[2] * w2l[2][c] for c in range(3)] + [1.0]
                for reg, (sem, _) in fxc_vs_sig.items():
                    if sem == "ATTRIBUTE":
                        v_env["inputs"][reg] = local_pos
                fxc_vs_vm.mpc_cbs["cb1"] = prim_cb
                vs_out = fxc_vs_vm.run(v_env)
                sv = vs_out.get(fxc_vs_sv, [0, 0, 0, 1])
                pre_v = pak_env["view_cb"][70]
                twpos = [pak_env["wpos"][c] + pre_v[c] for c in range(3)]
                fxc_wpo = [sv[c] - twpos[c] for c in range(3)]
                for c in range(3):
                    rec(f"WPO[{c}]", pw[c], fxc_wpo[c], idx)
        if verbose:
            print(f"Sample {idx}: PAK o0={tuple(round(x,4) for x in p_out.get('o0',[0]*4)[:3])} | FXC o0={tuple(round(x,4) for x in f_out.get('o0',[0]*4)[:3])}")
    if verbose:
        print(f"Dual-DXBC Max Error: {max_err:.6f} {worst}")
    return max_err, worst


class _PreshaderParser:
    """Recursive-descent evaluator for UE5 HLSL PreshaderBuffer comment expressions."""

    _TOKEN_RE = re.compile(
        r'\s*(?:'
        r'(?P<STR>(?:Param|TEX|VirtualTextureUniform)\["[^"]*"\]|Param\[[^\]]*\])'
        r'|(?P<NUM>(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?)'
        r'|(?P<ID>[A-Za-z_][A-Za-z0-9_]*)'
        r'|(?P<OP>[+\-*/(),.\[\]])'
        r')'
    )

    def __init__(self, scalar_params: dict, vector_params: dict, pak_mat: Optional[dict] = None):
        self.scalar_params = scalar_params or {}
        self.vector_params = vector_params or {}
        self.rvt_info = _extract_rvt_info(pak_mat) if pak_mat else None
        self.tokens: List[Tuple[str, str]] = []
        self.pos = 0

    def _lookup_param(self, expr_tok: str, prefer_scalar: bool = False) -> List[float]:
        m = re.search(r'"([^"]*)"', expr_tok)
        name = m.group(1) if m else expr_tok
        if expr_tok.startswith("TEX") or expr_tok.startswith("VirtualTextureUniform"):
            return [0.0, 0.0, 1.0, 1.0]
        if prefer_scalar and name in self.scalar_params:
            return [float(self.scalar_params[name])]
        if name in self.vector_params:
            v = [float(x) for x in self.vector_params[name][:4]]
            while len(v) < 4:
                v.append(0.0)
            return v
        if name in self.scalar_params:
            return [float(self.scalar_params[name])]
        return [0.0, 0.0, 0.0, 0.0]

    @staticmethod
    def _broadcast(a: List[float], b: List[float]) -> Tuple[List[float], List[float]]:
        if len(a) == len(b):
            return a, b
        if len(a) == 1:
            return a * len(b), b
        if len(b) == 1:
            return a, b * len(a)
        n = min(len(a), len(b))
        return a[:n], b[:n]

    @staticmethod
    def _swizzle(v: List[float], swiz: str) -> List[float]:
        idx_map = {"x": 0, "y": 1, "z": 2, "w": 3, "r": 0, "g": 1, "b": 2, "a": 3}
        out = []
        for c in swiz:
            i = idx_map.get(c, 0)
            out.append(v[i] if i < len(v) else (v[-1] if v else 0.0))
        return out

    def eval_expr(self, expr_str: str) -> List[float]:
        self.tokens = [(m.lastgroup, m.group(0).strip()) for m in self._TOKEN_RE.finditer(expr_str)]
        self.pos = 0
        if not self.tokens:
            return [0.0]
        return self._parse_add()

    def _peek(self) -> Optional[Tuple[str, str]]:
        return self.tokens[self.pos] if self.pos < len(self.tokens) else None

    def _consume(self, val: Optional[str] = None) -> Tuple[str, str]:
        tok = self.tokens[self.pos]
        if val is not None and tok[1] != val:
            raise ValueError(f"Expected '{val}', got '{tok[1]}'")
        self.pos += 1
        return tok

    def _parse_add(self) -> List[float]:
        lhs = self._parse_mul()
        while self._peek() and self._peek()[1] in ("+", "-"):
            _, op = self._consume()
            rhs = self._parse_mul()
            a, b = self._broadcast(lhs, rhs)
            lhs = [x + y if op == "+" else x - y for x, y in zip(a, b)]
        return lhs

    def _parse_mul(self) -> List[float]:
        lhs = self._parse_unary()
        while self._peek() and self._peek()[1] in ("*", "/"):
            _, op = self._consume()
            rhs = self._parse_unary()
            a, b = self._broadcast(lhs, rhs)
            if op == "*":
                lhs = [x * y for x, y in zip(a, b)]
            else:
                lhs = [x / y if abs(y) > 1e-30 else 0.0 for x, y in zip(a, b)]
        return lhs

    def _parse_unary(self) -> List[float]:
        if self._peek() and self._peek()[1] == "-":
            self._consume("-")
            return [-x for x in self._parse_unary()]
        if self._peek() and self._peek()[1] == "+":
            self._consume("+")
            return self._parse_unary()
        return self._parse_postfix()

    def _parse_postfix(self) -> List[float]:
        val = self._parse_primary()
        while self._peek() and self._peek()[1] in (".", "["):
            if self._peek()[1] == "[":
                self._consume("[")
                if self._peek() and self._peek()[0] == "NUM":
                    self._consume()
                if self._peek() and self._peek()[1] == "]":
                    self._consume("]")
                continue
            self._consume(".")
            nxt = self._peek()
            if nxt and nxt[0] == "ID":
                swiz = self._consume()[1]
                if swiz.startswith("VirtualTextureUniform"):
                    vt_idx = 0
                    if self._peek() and self._peek()[1] == "[":
                        self._consume("[")
                        if self._peek() and self._peek()[0] == "NUM":
                            vt_idx = int(float(self._consume()[1]))
                        if self._peek() and self._peek()[1] == "]":
                            self._consume("]")
                    if self.rvt_info is not None:
                        if vt_idx == 0:
                            val = list(self.rvt_info["origin"][:3]) + [0.0]
                        elif vt_idx == 1:
                            val = list(self.rvt_info["u_axis"][:3]) + [0.0]
                        elif vt_idx == 2:
                            val = list(self.rvt_info["v_axis"][:3]) + [0.0]
                        else:
                            val = [0.0, 0.0, 1.0, 1.0]
                    else:
                        val = [0.0, 0.0, 1.0, 1.0]
                elif all(c in "xyzwrgba" for c in swiz):
                    val = self._swizzle(val, swiz)
        return val

    def _parse_primary(self) -> List[float]:
        tok = self._peek()
        if not tok:
            return [0.0]
        kind, val = tok
        if kind == "NUM":
            self._consume()
            return [float(val)]
        if kind == "STR":
            self._consume()
            nxt = self._peek()
            prefer_scalar = (nxt is None or nxt[1] != ".")
            return self._lookup_param(val, prefer_scalar=prefer_scalar)
        if kind == "ID":
            self._consume()
            if self._peek() and self._peek()[1] == "(":
                self._consume("(")
                args: List[List[float]] = []
                if self._peek() and self._peek()[1] != ")":
                    args.append(self._parse_add())
                    while self._peek() and self._peek()[1] == ",":
                        self._consume(",")
                        args.append(self._parse_add())
                if self._peek() and self._peek()[1] == ")":
                    self._consume(")")
                return self._eval_call(val, args)
            return [0.0]
        if val == "(":
            self._consume("(")
            inner = self._parse_add()
            if self._peek() and self._peek()[1] == ")":
                self._consume(")")
            return inner
        self._consume()
        return [0.0]

    def _eval_call(self, fn: str, args: List[List[float]]) -> List[float]:
        if fn == "Append":
            out: List[float] = []
            for a in args:
                out.extend(a)
            return out or [0.0]
        if fn in ("float4", "float3", "float2"):
            out = []
            for a in args:
                out.extend(a)
            return out[: int(fn[-1])] if out else [0.0]
        if fn == "Rcp" and args:
            return [1.0 / x if abs(x) > 1e-30 else 0.0 for x in args[0]]
        if fn == "Saturate" and args:
            return [max(0.0, min(1.0, x)) for x in args[0]]
        if fn == "Abs" and args:
            return [abs(x) for x in args[0]]
        if fn == "Sin" and args:
            return [math.sin(x) for x in args[0]]
        if fn == "Cos" and args:
            return [math.cos(x) for x in args[0]]
        if fn == "Sqrt" and args:
            return [math.sqrt(max(0.0, x)) for x in args[0]]
        if fn == "Floor" and args:
            return [math.floor(x) for x in args[0]]
        if fn == "Ceil" and args:
            return [math.ceil(x) for x in args[0]]
        if fn == "Frac" and args:
            return [x - math.floor(x) for x in args[0]]
        if fn == "Round" and args:
            return [round(x) for x in args[0]]
        if fn == "Sign" and args:
            return [1.0 if x > 0 else (-1.0 if x < 0 else 0.0) for x in args[0]]
        if fn == "Max" and len(args) >= 2:
            a, b = self._broadcast(args[0], args[1])
            return [max(x, y) for x, y in zip(a, b)]
        if fn == "Min" and len(args) >= 2:
            a, b = self._broadcast(args[0], args[1])
            return [min(x, y) for x, y in zip(a, b)]
        if fn == "Clamp" and len(args) >= 3:
            a, lo = self._broadcast(args[0], args[1])
            a, hi = self._broadcast(a, args[2])
            return [max(l, min(h, x)) for x, l, h in zip(a, lo, hi)]
        if fn == "Dot" and len(args) >= 2:
            a, b = self._broadcast(args[0], args[1])
            return [sum(x * y for x, y in zip(a, b))]
        return args[0] if args else [0.0]


def _parse_preshader_df_defs(ue_hlsl_text: str) -> List[Tuple[List[Tuple[int, int]], List[Tuple[int, int]]]]:
    """Extract MakeDFVector3(High, Low) preshader buffer scalar slot coordinates from UE5 HLSL."""
    lane_map = {"x": 0, "y": 1, "z": 2, "w": 3, "r": 0, "g": 1, "b": 2, "a": 3}

    def _expand_coords(expr: str) -> List[Tuple[int, int]]:
        coords: List[Tuple[int, int]] = []
        for cm in re.finditer(r'PreshaderBuffer\[(\d+)\]\.([xyzwrgba]+)', expr):
            s_idx = int(cm.group(1))
            for ch in cm.group(2):
                coords.append((s_idx, lane_map[ch]))
        return coords

    defs: List[Tuple[List[Tuple[int, int]], List[Tuple[int, int]]]] = []
    pat = re.compile(
        r'#define\s+__Material_PreshaderBuffer_\d+\s+(?:DFToWS\()?MakeDFVector3\(\s*float3\(([^)]+)\)\s*,\s*float3\(([^)]+)\)\s*\)'
    )
    for dm in pat.finditer(ue_hlsl_text or ""):
        hi = _expand_coords(dm.group(1))
        lo = _expand_coords(dm.group(2))
        if len(hi) >= 3 and len(lo) >= 3:
            defs.append((hi[:3], lo[:3]))
    return defs


def _eval_ue_preshader_cb(
    ue_hlsl_text: str,
    scalar_params: dict,
    vector_params: dict,
    float4_count: int,
    vs_segments: Optional[list] = None,
    pak_mat: Optional[dict] = None,
) -> Tuple[List[List[float]], List[List[float]]]:
    """Evaluate UE5 `// PreshaderBuffer[i].comp = ...` assignments into PS and compacted VS CB arrays."""
    slots: List[List[float]] = [[0.0, 0.0, 0.0, 0.0] for _ in range(max(float4_count, 16))]
    parser = _PreshaderParser(scalar_params, vector_params, pak_mat=pak_mat)
    df_defs = _parse_preshader_df_defs(ue_hlsl_text)
    df_used = [False] * len(df_defs)
    lane_map = {"x": 0, "y": 1, "z": 2, "w": 3, "r": 0, "g": 1, "b": 2, "a": 3}
    for raw_ln in ue_hlsl_text.splitlines():
        s = raw_ln.strip()
        if s.startswith("// Preshader parameter reference counts:"):
            break
        m = re.match(r'^//\s*PreshaderBuffer\[(\d+)\](?:\.([xyzw]+))?\s*=\s*(.+)$', s)
        if not m:
            continue
        idx = int(m.group(1))
        mask = m.group(2) or ""
        rhs = m.group(3).strip()
        while idx >= len(slots):
            slots.append([0.0, 0.0, 0.0, 0.0])
        val = parser.eval_expr(rhs)
        if not mask:
            matched_df = -1
            for di, (hi, _) in enumerate(df_defs):
                if (not df_used[di]) and hi[0][0] == idx:
                    matched_df = di
                    break
            if matched_df >= 0 and ("VirtualTextureUniform" in rhs or len(val) >= 3):
                df_used[matched_df] = True
                hi, lo = df_defs[matched_df]
                for ci in range(3):
                    hs, hl = hi[ci]
                    ls, ll = lo[ci]
                    while max(hs, ls) >= len(slots):
                        slots.append([0.0, 0.0, 0.0, 0.0])
                    slots[hs][hl] = float(val[ci]) if ci < len(val) else 0.0
                    slots[ls][ll] = 0.0
                continue
            mask = "xyzw"
        if len(val) == 1 and len(mask) > 1:
            val = val * len(mask)
        for ci, ch in enumerate(mask):
            if ci < len(val):
                slots[idx][lane_map[ch]] = float(val[ci])

    if vs_segments:
        flat_src = [f for vec in slots for f in vec]
        max_dst_bytes = max((int(seg.get("dst", 0)) + int(seg.get("size", 0))) for seg in vs_segments)
        vs_slots: List[List[float]] = [[0.0, 0.0, 0.0, 0.0] for _ in range((max_dst_bytes + 15) // 16)]
        flat_dst = [0.0] * (len(vs_slots) * 4)
        for seg in vs_segments:
            src_f = int(seg.get("src", 0)) // 4
            dst_f = int(seg.get("dst", 0)) // 4
            cnt_f = int(seg.get("size", 0)) // 4
            for k in range(cnt_f):
                if src_f + k < len(flat_src) and dst_f + k < len(flat_dst):
                    flat_dst[dst_f + k] = flat_src[src_f + k]
        vs_slots = [flat_dst[i : i + 4] for i in range(0, len(flat_dst), 4)]
    else:
        vs_slots = [list(v) for v in slots]

    if re.search(r'\bTextureLoadVirtualPageTable', ue_hlsl_text or ""):
        vt_pt_count = len(set(re.findall(r'\bVIRTUALTEXTURE_PAGETABLE_(\d+)\b', ue_hlsl_text)))
        vt_phys_count = len(set(re.findall(r'__Material_UB__\.VirtualTexturePhysical_(\d+)\b', ue_hlsl_text)))
        if vt_pt_count > 0:
            vt_header: List[List[Any]] = []
            for _ in range(vt_pt_count):
                vt_header.append([1.0, 1.0, 1.0, 1.0])
                vt_header.append([RawU32(0), RawU32(0), RawU32(0), RawU32(0)])
            for _ in range(vt_phys_count):
                vt_header.append([RawU32(0), 1.0, 0.0, 1.0])
            slots = vt_header + slots

    return slots, vs_slots


def _detect_scene_textures(
    asm_text: str,
    view_cb_idx: int,
    inv_z_slot: int,
    scale_bias_slots: Tuple[int, ...],
    pre_exposure_slot: int,
    excluded_regs: set,
    pp_cb_idx: int = -1,
    screen_to_tw_slots: Tuple[int, ...] = (),
    buf_inv_size_slot: int = -1,
) -> Dict[str, str]:
    """Identify engine SceneDepth and SceneColor texture registers by DXBC access patterns."""
    found: Dict[str, str] = {}
    if view_cb_idx < 0:
        return found
    lines = asm_text.splitlines()
    invz_tok = f"cb{view_cb_idx}[{inv_z_slot}]"
    sb_toks = [f"cb{view_cb_idx}[{s}]" for s in scale_bias_slots]
    preexp_tok = f"cb{view_cb_idx}[{pre_exposure_slot}]"
    pp_vp_toks = [f"cb{pp_cb_idx}[0]", f"cb{pp_cb_idx}[1]"] if pp_cb_idx >= 0 else []
    stw_toks = [f"cb{view_cb_idx}[{s}]" for s in screen_to_tw_slots]
    buf_tok = f"cb{view_cb_idx}[{buf_inv_size_slot}]" if buf_inv_size_slot >= 0 else ""
    for i, ln in enumerate(lines):
        m = re.search(r'^\s*sample[_a-z0-9]*(?:\s*\[[^\]]*\])?\(texture2d\)\([^)]*\)[^,]*,\s*[^,]+,\s*(t\d+)\.', ln)
        if not m:
            continue
        t_reg = m.group(1)
        if t_reg in excluded_regs or t_reg in found:
            continue
        after_lines = lines[i + 1 : i + 10]
        after = "\n".join(after_lines)
        before_lines = lines[max(0, i - 6) : i]
        before = "\n".join(before_lines)
        # Scope UV-transform tokens (pp_vp_toks, sb_toks) to the current sample's own UV reg setup,
        # never bleeding across a preceding sample instruction into a material texture.
        uv_before_lines = []
        for bl in reversed(before_lines):
            if re.search(r'^\s*sample[_a-z0-9]*', bl):
                break
            uv_before_lines.append(bl)
        uv_before = "\n".join(uv_before_lines)
        # Deferred world normals are sampled at mip zero and decoded with
        # xyz * 2 - 1. UE5 sometimes splits the MAD into a MUL and ADD.
        dst = re.search(r'\)\s+(r\d+)\.([xyzw]{3}),', ln)
        if dst and 'sample_l' in ln and i + 1 < len(lines):
            reg = dst.group(1)
            unpack = re.sub(r'\s*\[precise[^]]*\]', '', lines[i + 1].strip())
            if (re.match(rf'(?:mad|mul)\s+{reg}\.\w+,\s*{reg}\.', unpack)
                    and len(re.findall(r'(?<![\d.])2\.0+\b', unpack)) == 3
                    and len(re.findall(r'-1\.0+\b', '\n'.join(lines[i+1:i+3]))) >= 3):
                found[t_reg] = '__SceneWorldNormal__'
                continue
        if (invz_tok in after and ("sample_l" in ln or invz_tok in lines[i + 1 : i + 4])) or (
            "sample_l" in ln and pp_cb_idx >= 0 and (any(tok in after for tok in stw_toks) or (buf_tok and buf_tok in uv_before))
        ):
            found[t_reg] = "__SceneDepthTexture__"
        elif "sample_b" not in ln and (any(tok in uv_before for tok in sb_toks) or preexp_tok in after or (pp_vp_toks and any(tok in uv_before for tok in pp_vp_toks))):
            found[t_reg] = "__SceneColorTexture__"
    return found


def _resolve_ue_tex_name(t_entry: dict, pak_mat: Optional[dict], is_vs: bool = False) -> str:
    """Resolve Unreal Texture2D entry name, replacing DefaultTexture using Pak param/slot metadata."""
    tex_name = str(t_entry.get("Texture") or "")
    param_name = str(t_entry.get("Param") or "")
    if (not tex_name or tex_name == "DefaultTexture") and pak_mat and param_name:
        ps_slots = pak_mat.get("VsTextureSlots" if is_vs else "PsTextureSlots") or {}
        ps_params = pak_mat.get("VsTextureParamNames" if is_vs else "PsTextureParamNames") or {}
        for t_reg, pname in ps_params.items():
            if pname == param_name and t_reg in ps_slots:
                return str(ps_slots[t_reg])
        for t_reg, pname in ps_params.items():
            if str(pname).lower() == param_name.lower() and t_reg in ps_slots:
                return str(ps_slots[t_reg])
        for v_slot in ps_slots.values():
            if str(v_slot) == param_name or str(v_slot).lower() == param_name.lower():
                return str(v_slot)
    return tex_name or param_name or f"Tex_{t_entry['Index']}"


def _collect_rvt_pt_and_phys_regs(asm_text: str, hlsl_text: str, is_vs: bool) -> Tuple[set, List[str]]:
    """Collect UE5 RVT page-table (uint) registers and ordered VirtualTexturePhysical registers."""
    pt_regs: set = set()
    phys_regs: List[str] = []
    if is_vs or not asm_text or not hlsl_text or not re.search(r'\bTextureLoadVirtualPageTable', hlsl_text):
        return pt_regs, phys_regs
    for ln in asm_text.splitlines():
        m_u = re.match(r'^\s*dcl_resource_texture2d\s+\(uint[^)]*\)\s+(t\d+)\s*$', ln)
        if m_u:
            pt_regs.add(m_u.group(1))
    vt_phys_count = len(set(re.findall(r'__Material_UB__\.VirtualTexturePhysical_(\d+)\b', hlsl_text)))
    if pt_regs and vt_phys_count > 0:
        min_pt_idx = min((int(r[1:]) for r in pt_regs if r[1:].isdigit()), default=-1)
        saw_pt_ld = False
        for ln in asm_text.splitlines():
            s = ln.strip()
            m_ld = re.match(r'^ld_indexable(?:\s*\[[^\]]*\])?\(texture2d\)\(uint[^)]*\)\s+[^,]+,\s*[^,]+,\s*(t\d+)\.', s)
            if m_ld and m_ld.group(1) in pt_regs:
                saw_pt_ld = True
                continue
            if saw_pt_ld:
                m_sp = re.match(r'^sample_l(?:_indexable)?(?:\s*\[[^\]]*\])?\(texture2d\)\([^)]*\)[^,]*,\s*[^,]+,\s*(t\d+)\.', s)
                if m_sp:
                    tr = m_sp.group(1)
                    tr_idx = int(tr[1:]) if tr[1:].isdigit() else -1
                    if tr not in pt_regs and tr not in phys_regs and tr_idx > min_pt_idx:
                        phys_regs.append(tr)
                        if len(phys_regs) >= vt_phys_count:
                            break
    return pt_regs, phys_regs


def _collect_pak_rvt_phys_regs(pak_mat: Optional[dict]) -> List[str]:
    """Collect PAK RVT physical cache registers sampled inside page-table blocks."""
    if not pak_mat:
        return []
    pak_asm = pak_mat.get("PixelShaderAsm") or ""
    ps_slots = pak_mat.get("PsTextureSlots") or {}
    phys_regs: List[str] = []
    saw_pt = False
    for ln in pak_asm.splitlines():
        s = ln.strip()
        if re.match(r'^ld_indexable(?:\s*\[[^\]]*\])?\(texture2d\)\(uint', s):
            saw_pt = True
            continue
        if saw_pt:
            if s.startswith("sample"):
                m_t = re.search(r'\b(t\d+)\b', s)
                if m_t:
                    tr = m_t.group(1)
                    if tr not in ps_slots and tr not in phys_regs:
                        phys_regs.append(tr)
            elif s.startswith("else") or s.startswith("endif"):
                saw_pt = False
    return phys_regs


def _parse_ue5_dxbc_cbs_and_tex(
    asm_text: str,
    hlsl_text: str,
    ue_textures_2d: list,
    ub_map: dict,
    known_mat_cb: int,
    pak_mat: Optional[dict] = None,
    view_offsets: Optional[dict] = None,
    is_vs: bool = False,
    srvs: Optional[list] = None,
    domain: str = "",
) -> Tuple[int, int, Dict[str, str], Dict[str, int], List[int]]:
    """Determine (mat_cb_idx, view_cb_idx, tex_slots_map, mpc_cb_slots, zero_cb_idxs) for a UE5 SM5 DXBC disassembly."""
    view_cb_idx = -1
    for k, v in (ub_map or {}).items():
        if v == "View" and str(k).isdigit():
            view_cb_idx = int(k)
            break

    dcl_cbs: List[Tuple[int, int]] = []
    for ln in asm_text.splitlines():
        m = re.match(r'^\s*dcl_constantbuffer\s+CB(\d+)\[(\d+)\]', ln)
        if m:
            dcl_cbs.append((int(m.group(1)), int(m.group(2))))

    known_ub_idxs = {int(k) for k in (ub_map or {}) if str(k).isdigit()}
    mat_cb_idx = known_mat_cb if known_mat_cb >= 0 else -1
    if mat_cb_idx < 0 and not is_vs:
        candidates = [idx for idx, _ in dcl_cbs if idx not in known_ub_idxs]
        if candidates:
            mat_cb_idx = candidates[-1]

    zero_ubs = {
        "InstanceCulling", "Pass", "TranslucentBasePass", "OpaqueBasePass",
        "ReflectionCaptureSM5", "MobileBasePass", "MobileOpaqueBasePass", "MobileTranslucentBasePass",
    }
    if is_vs:
        if (pak_mat or {}).get("VsMpcCbSlots"):
            mc_text = hlsl_text
        else:
            m_wpo = re.search(r'GetMaterialWorldPositionOffsetRaw\(.*?(?=\nfloat|\Z)', hlsl_text, re.DOTALL)
            mc_text = m_wpo.group(0) if m_wpo else ""
    else:
        mc_text = hlsl_text
    per_col_min_sz: Dict[int, int] = {}
    for m in re.finditer(r'MaterialCollection(\d+)\.(?:Vectors|Scalars)\[(\d+)\]', mc_text):
        col_k, elem_idx = int(m.group(1)), int(m.group(2))
        per_col_min_sz[col_k] = max(per_col_min_sz.get(col_k, 0), elem_idx + 1)
    has_mc = bool(per_col_min_sz)
    min_mc_sz = min(per_col_min_sz.values()) if per_col_min_sz else 1
    mpc_cb_slots: Dict[str, int] = {}
    zero_cb_idxs: List[int] = []
    mc_candidates: List[Tuple[int, int]] = []
    pp_cb_idx = 0 if ("MD_PostProcess" in domain and mat_cb_idx != 0 and view_cb_idx != 0) else -1
    for cb_idx, cb_sz in dcl_cbs:
        if cb_idx in (mat_cb_idx, view_cb_idx) or (pp_cb_idx >= 0 and cb_idx == pp_cb_idx):
            continue
        if cb_idx in known_ub_idxs:
            if str((ub_map or {}).get(str(cb_idx), "")) in zero_ubs:
                zero_cb_idxs.append(cb_idx)
            continue
        if has_mc and cb_sz not in (90, 204, 209, 3069) and min_mc_sz <= cb_sz <= 512:
            mc_candidates.append((cb_idx, cb_sz))
        else:
            zero_cb_idxs.append(cb_idx)

    if mc_candidates:
        pak_mpc_map = (pak_mat or {}).get("VsMpcCbSlots" if is_vs else "PsMpcCbSlots") or {}
        active_mpcs = list(dict.fromkeys(int(v) for v in pak_mpc_map.values()))
        pak_mpcs = (pak_mat or {}).get("ParameterCollections") or []
        if not active_mpcs and pak_mpcs:
            active_mpcs = list(range(len(pak_mpcs)))
        pak_asm_str = (pak_mat or {}).get("VertexShaderAsm" if is_vs else "PixelShaderAsm") or ""
        pak_cb_sizes = {int(m.group(1)): int(m.group(2)) for m in re.finditer(r'^\s*dcl_constantbuffer\s+CB(\d+)\[(\d+)\]', pak_asm_str, re.MULTILINE | re.IGNORECASE)}
        pak_mpc_sz: Dict[int, int] = {}
        for cb_k, m_idx in pak_mpc_map.items():
            if cb_k.startswith("cb") and cb_k[2:].isdigit():
                pak_mpc_sz[int(m_idx)] = pak_cb_sizes.get(int(cb_k[2:]), 0)
        sorted_cands = sorted(mc_candidates, key=lambda pair: (pair[1], pair[0]))
        ordered_cols = sorted(per_col_min_sz.items(), key=lambda kv: (kv[1], kv[0]))
        if len(sorted_cands) > len(ordered_cols):
            for cb_idx, _ in sorted_cands[len(ordered_cols):]:
                zero_cb_idxs.append(cb_idx)
            sorted_cands = sorted_cands[:len(ordered_cols)]
        if pak_mpc_sz and len(active_mpcs) >= len(sorted_cands):
            ordered_mpcs = sorted(active_mpcs, key=lambda m: (pak_mpc_sz.get(m, 0), m))
            used_m = set()
            for (cb_idx, cb_sz), (col_k, req_sz) in zip(sorted_cands, ordered_cols):
                avail_m = [m for m in ordered_mpcs if m not in used_m]
                if not avail_m:
                    zero_cb_idxs.append(cb_idx)
                    continue
                best_m = min(avail_m, key=lambda m: (0 if pak_mpc_sz.get(m, cb_sz) >= req_sz else 1, abs(pak_mpc_sz.get(m, cb_sz) - cb_sz)))
                used_m.add(best_m)
                mpc_cb_slots[f"cb{cb_idx}"] = best_m
        else:
            remaining = list(active_mpcs)
            for cb_idx, _ in sorted_cands:
                if remaining:
                    mpc_cb_slots[f"cb{cb_idx}"] = remaining.pop(0)
                else:
                    zero_cb_idxs.append(cb_idx)

    ub_prefix = "__Material_UB_VS__" if is_vs else "__Material_UB__"
    used_indices = sorted({int(m.group(1)) for m in re.finditer(rf'{ub_prefix}\.Texture2D_(\d+)\b', hlsl_text)})
    dcl_2d_regs = []
    for ln in asm_text.splitlines():
        m = re.match(r'^\s*dcl_resource_texture2d\s+.*?\b(t\d+)\s*$', ln)
        if m:
            dcl_2d_regs.append(m.group(1))

    vt_pt_regs, vt_phys_regs = _collect_rvt_pt_and_phys_regs(asm_text, hlsl_text, is_vs)
    vt_phys_set = set(vt_phys_regs)

    scene_tex_regs: Dict[str, str] = {}
    root_srv_regs: set = set()
    if not is_vs:
        if srvs and view_cb_idx != 0:
            for s_ent in srvs:
                if int(s_ent.get("cb", -1)) == 0 and s_ent.get("t") is not None:
                    r_name = f"t{int(s_ent['t'])}"
                    root_srv_regs.add(r_name)
                    if "MD_PostProcess" in domain:
                        scene_tex_regs[r_name] = "__SceneColorTexture__"
        if view_cb_idx >= 0:
            vo = view_offsets or {}
            inv_z_slot = int(vo.get("InvDeviceZToWorldZTransform", 1312)) // 16
            uv_mm_slot = int(vo.get("BufferBilinearUVMinMax", 2512)) // 16
            sb_slot = int(vo.get("ScreenPositionScaleBias", 1328)) // 16
            pre_exp_slot = int(vo.get("PreExposure", 2568)) // 16
            stw_slot = int(vo.get("ScreenToTranslatedWorld", 832)) // 16
            buf_slot = int(vo.get("BufferSizeAndInvSize", 2496)) // 16
            detected = _detect_scene_textures(
                asm_text, view_cb_idx, inv_z_slot, (uv_mm_slot, sb_slot), pre_exp_slot,
                set(root_srv_regs) | vt_pt_regs | vt_phys_set, pp_cb_idx=pp_cb_idx,
                screen_to_tw_slots=(stw_slot, stw_slot + 1, stw_slot + 2, stw_slot + 3),
                buf_inv_size_slot=buf_slot,
            )
            scene_tex_regs.update(detected)
            # FPostProcessMaterialPS / FDeferredDecalPS can sample SceneDepth/CustomDepth at level 0 before user textures
            if "MD_PostProcess" in domain or "MD_DeferredDecal" in domain:
                for ln in asm_text.splitlines():
                    ms = re.search(r'^\s*sample_l(?:_indexable)?(?:\s*\[[^\]]*\])?\(texture2d\)[^,]*,\s*[^,]+,\s*(t\d+)\.', ln)
                    if ms and ms.group(1) not in root_srv_regs and ms.group(1) not in scene_tex_regs and ms.group(1) not in vt_pt_regs and ms.group(1) not in vt_phys_set:
                        if f"{ub_prefix}.Texture2D_" not in hlsl_text or len([r for r in dcl_2d_regs if r not in root_srv_regs and r not in scene_tex_regs and r not in vt_pt_regs and r not in vt_phys_set]) > len(used_indices):
                            scene_tex_regs[ms.group(1)] = "__SceneDepthTexture__"

    avail_2d_regs = [
        r for r in dcl_2d_regs
        if r not in root_srv_regs and r not in scene_tex_regs and r not in vt_pt_regs and r not in vt_phys_set
    ]
    tex_by_idx = {int(t["Index"]): _resolve_ue_tex_name(t, pak_mat, is_vs=is_vs) for t in (ue_textures_2d or [])}
    tex_slots: Dict[str, str] = {}
    if used_indices and len(avail_2d_regs) >= len(used_indices):
        assigned_regs = avail_2d_regs[-len(used_indices):]
        for t_reg, ti in zip(assigned_regs, used_indices):
            tex_slots[t_reg] = tex_by_idx.get(ti, f"Tex_{ti}")
    elif used_indices and len([r for r in dcl_2d_regs if r not in root_srv_regs and r not in scene_tex_regs]) >= len(used_indices):
        assigned_regs = [r for r in dcl_2d_regs if r not in root_srv_regs and r not in scene_tex_regs][-len(used_indices):]
        for t_reg, ti in zip(assigned_regs, used_indices):
            tex_slots[t_reg] = tex_by_idx.get(ti, f"Tex_{ti}")
    elif (not is_vs) and (not hlsl_text) and tex_by_idx and len(avail_2d_regs) >= len(tex_by_idx):
        sorted_idxs = sorted(tex_by_idx)
        for t_reg, ti in zip(avail_2d_regs[-len(sorted_idxs):], sorted_idxs):
            tex_slots[t_reg] = tex_by_idx[ti]

    if vt_phys_regs:
        pak_phys = _collect_pak_rvt_phys_regs(pak_mat)
        for idx_p, ue_reg in enumerate(vt_phys_regs):
            if ue_reg not in tex_slots and idx_p < len(pak_phys):
                tex_slots[ue_reg] = pak_phys[idx_p]

    if scene_tex_regs:
        for k_s, v_s in scene_tex_regs.items():
            if k_s not in tex_slots:
                tex_slots[k_s] = v_s

    return mat_cb_idx, view_cb_idx, tex_slots, mpc_cb_slots, zero_cb_idxs


def _pack_ue5_instance_transform(opos: List[float], oscale: List[float]) -> Tuple[List[Any], List[float]]:
    """Pack Identity rotation + arbitrary oscale + opos into UE5 InstanceSceneData slots [1], [2]."""
    max_s = max(abs(oscale[0]), abs(oscale[1]), abs(oscale[2]), 1e-6)
    p = max(1, int(math.ceil(math.log2(max_s))) + 1)
    factor = 2.0 ** (p - 15)
    ux = max(0, min(65535, int(round(oscale[0] / factor)) + 32768))
    uy = max(0, min(65535, int(round(oscale[1] / factor)) + 32768))
    uz = max(0, min(65535, int(round(oscale[2] / factor)) + 32768))
    exp_bits = (0x7F + p) & 0xFFFF
    rot_scale = [
        RawU32(0x80008000),
        RawU32(0x00004000),
        RawU32(ux | (uy << 16)),
        RawU32(uz | (exp_bits << 16)),
    ]
    trans = [float(opos[0]), float(opos[1]), float(opos[2]), 0.0]
    return rot_scale, trans


def _build_ue5_vs_resources(
    asm_text: str,
    opos: List[float],
    oscale: List[float],
    u: float,
    v: float,
    vcol: List[float],
) -> Tuple[Dict[str, dict], Dict[str, Any]]:
    """Infer UE5 GPUScene structured buffers and VertexFactory typed buffers from VS DXBC."""
    struct_decls: List[Tuple[str, int]] = []
    typed_regs: List[str] = []
    prim_reg = ""
    tangent_reg = ""
    texcoord_reg = ""

    for ln in asm_text.splitlines():
        s = ln.strip()
        m_sb = re.match(r'^dcl_resource_structured\s+(t\d+),\s*(\d+)', s)
        if m_sb:
            struct_decls.append((m_sb.group(1), int(m_sb.group(2))))
            continue
        m_buf = re.match(r'^dcl_resource_buffer\s+\([^)]+\)\s+(t\d+)', s)
        if m_buf:
            typed_regs.append(m_buf.group(1))
            continue

    lines = asm_text.splitlines()
    for idx_l, ln in enumerate(lines):
        # LocalVF UV fetch uses VertexId * NumTexCoords. Pre-skinned
        # position buffers can sit between UV and tangent declarations.
        stride_mul = re.search(r'\bimul(?:\s*\[[^]]+\])?\s+null,\s*(r\d+)\.([xyzw]),\s*[^,]+,\s*cb\d+\[0\]\.y\b', ln)
        if stride_mul and idx_l + 1 < len(lines):
            reg, lane = stride_mul.groups()
            fetch = re.search(rf'\bld_indexable.*?\(buffer\).*?\s+[^,]+,\s*{reg}\.{lane}+,\s*(t\d+)\.', lines[idx_l + 1])
            if fetch and fetch.group(1) in typed_regs:
                texcoord_reg = fetch.group(1)
        if not prim_reg and ("imul" in ln or "imad" in ln) and (", l(44" in ln or ", 44," in ln):
            for back in range(idx_l + 1, min(len(lines), idx_l + 6)):
                m_ld = re.search(r'\bld_structured_indexable\b.*?\b(t\d+)\.', lines[back])
                if m_ld:
                    prim_reg = m_ld.group(1)
                    break
        if not tangent_reg and "bfi" in ln and "l(31)" in ln and "l(1)" in ln and idx_l + 1 < len(lines):
            m_t = re.search(r'\bld_indexable\b.*?\b(t\d+)\.', lines[idx_l + 1])
            if m_t:
                tangent_reg = m_t.group(1)

    struct_buffers: Dict[str, dict] = {}
    rot_scale, inst_trans = _pack_ue5_instance_transform(opos, oscale)
    inst_reg = ""
    for reg, stride in struct_decls:
        if stride == 4:
            struct_buffers[reg] = {0: [RawU32(0), RawU32(0), RawU32(0), RawU32(0)]}
        elif stride == 16:
            if reg == prim_reg:
                struct_buffers[reg] = {
                    0: [RawU32(0x00008000), RawU32(0), RawU32(0), RawU32(0)],
                    1: [0.0, 0.0, 0.0, 0.0],
                    2: [float(oscale[0]), 0.0, 0.0, float(opos[0])],
                    3: [0.0, float(oscale[1]), 0.0, float(opos[1])],
                    4: [0.0, 0.0, float(oscale[2]), float(opos[2])],
                    5: [1.0 / oscale[0], 0.0, 0.0, -opos[0] / oscale[0]],
                    6: [0.0, 1.0 / oscale[1], 0.0, -opos[1] / oscale[1]],
                    7: [0.0, 0.0, 1.0 / oscale[2], -opos[2] / oscale[2]],
                    17: [1.0 / oscale[i] for i in range(3)] + [100.0],
                    18: [0.0, 0.0, 0.0, 100.0],
                    19: [float(opos[0]), float(opos[1]), float(opos[2]), 0.0],
                    21: [float(opos[0]), float(opos[1]), float(opos[2]), 0.0],
                    22: [0.0, 1.0, 0.0, 0.0],
                    23: [float(oscale[0]), float(oscale[1]), float(oscale[2]), 1.0],
                    32: [-1.0, 0.0, 0.0, 0.0],
                }
            elif not inst_reg:
                inst_reg = reg
                struct_buffers[reg] = {
                    0: [RawU32(0), RawU32(0), RawU32(0), RawU32(0)],
                    1: rot_scale,
                    2: inst_trans,
                }
            else:
                struct_buffers[reg] = {}

    if not texcoord_reg and tangent_reg and typed_regs and tangent_reg in typed_regs:
        t_pos = typed_regs.index(tangent_reg)
        if t_pos > 0:
            texcoord_reg = typed_regs[t_pos - 1]

    typed_buffers: Dict[str, Any] = {}
    for reg in typed_regs:
        if reg == tangent_reg:
            typed_buffers[reg] = lambda r_idx, dst, swiz: [1.0, 0.0, 0.0, 0.0] if (r_idx & 1) == 0 else [0.0, 0.0, 1.0, 1.0]
        elif reg == texcoord_reg:
            typed_buffers[reg] = lambda r_idx, dst, swiz, _u=u, _v=v: (
                [_u * 0.5, _v * 0.5, _u * 0.5, _v * 0.5] if (r_idx & 1) == 1 else [_u, _v, _u, _v]
            )
        elif tangent_reg and int(reg[1:]) > int(tangent_reg[1:]):
            # Manual vertex-fetch Color buffer stores BGRA in memory (swizzled .zyxw / .bgra by VF)
            typed_buffers[reg] = {0: [vcol[2], vcol[1], vcol[0], vcol[3]]}
        else:
            typed_buffers[reg] = {0: [0.0, 0.0, 0.0, 0.0]}

    return struct_buffers, typed_buffers


def _set_view_member(view_cb: dict, offsets: dict, name: str, vec4: List[float], offset_slots: int = 0) -> None:
    if name not in offsets:
        return
    byte_off = int(offsets[name]) + offset_slots * 16
    slot = byte_off // 16
    lane0 = (byte_off % 16) // 4
    n_elems = min(4 - lane0, len(vec4))
    cur = list(view_cb.get(slot, [0.0, 0.0, 0.0, 0.0]))
    for i in range(n_elems):
        cur[lane0 + i] = vec4[i]
    view_cb[slot] = cur


def _build_ue5_env(
    pak_env: dict,
    audit: dict,
    ue_sig: dict,
    tex_slots: dict,
    ub_map: dict,
    mat_cb_idx: int,
    view_cb_idx: int,
    pak_mat: dict,
    zero_cb_idxs: Optional[List[int]] = None,
    is_vs: bool = False,
    asm_text: str = "",
) -> dict:
    """Construct a DxbcVM execution environment matching pak_env using UE5 ViewCbOffsets & UB metadata."""
    offsets = audit.get("ViewCbOffsets", {})
    wpos = pak_env["wpos"]
    cam = pak_env["cam"]
    opos = pak_env["obj_pos"]
    oscale = pak_env["obj_scale"]
    u, v = pak_env["uv0"]
    t_val = pak_env["time"]
    vcol = pak_env["vcol"]
    dom = str(audit.get("MaterialDomain", ""))
    vf = str(audit.get("UeVsShaderType" if is_vs else "UePsShaderType", "") or audit.get("PakPsVertexFactory", ""))
    is_decal_dom = "MD_DeferredDecal" in dom
    is_ui_dom = "MD_UI" in dom
    is_lf_dom = "MD_LightFunction" in dom
    is_pp_dom = "MD_PostProcess" in dom

    if is_decal_dom:
        twpos = [u, v, 0.0]
        pre_view = [0.0, 0.0, 0.0]
    else:
        twpos = [-cam[0] * 200.0, -cam[1] * 200.0, -cam[2] * 200.0]
        pre_view = [twpos[i] - wpos[i] for i in range(3)]

    view_cb: Dict[int, List[float]] = {}
    i4 = [[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]]
    for m_name in (
        "TranslatedWorldToClip", "RelativeWorldToClip", "ClipToRelativeWorld",
        "TranslatedWorldToView", "ViewToTranslatedWorld", "TranslatedWorldToCameraView",
        "CameraViewToTranslatedWorld", "ViewToClip", "ViewToClipNoAA", "ClipToView",
        "ClipToTranslatedWorld", "SVPositionToTranslatedWorld", "ScreenToRelativeWorld",
        "ScreenToTranslatedWorld",
    ):
        for r in range(4):
            if m_name == "RelativeWorldToClip":
                row = [
                    [1.0, 0.0, 0.0, 0.0],
                    [0.0, 1.0, 0.0, 0.0],
                    [0.0, 0.0, 0.0, 1.0],
                    [pre_view[0], pre_view[1], 0.0, pre_view[2]],
                ][r]
            else:
                row = [0.0, 0.0, 1.0, 0.0] if (r == 3 and m_name in ("ViewToClip", "ViewToClipNoAA")) else i4[r]
            _set_view_member(view_cb, offsets, m_name, row, r)

    _set_view_member(view_cb, offsets, "ViewForward", [1.0, 1.0, 1.0, 1.0] if is_ui_dom else [0.0, 1.0, 0.0, 0.0])
    _set_view_member(view_cb, offsets, "ViewUp", [0.0, 1.0, 0.0, 0.0])
    _set_view_member(view_cb, offsets, "ViewRight", [1.0, 0.0, 0.0, 0.0])
    _set_view_member(view_cb, offsets, "InvDeviceZToWorldZTransform", [0.0, 0.0, 0.0, -0.005])
    _set_view_member(view_cb, offsets, "TranslatedWorldCameraOrigin", [0.0, 0.0, 0.0, 1.0])
    _set_view_member(view_cb, offsets, "ViewOriginHigh", [0.0, 0.0, 0.0, 0.0])
    _set_view_member(view_cb, offsets, "ViewOriginLow", [0.0, 0.0, 0.0, 0.0])
    _set_view_member(view_cb, offsets, "WorldViewOriginHigh", [0.0, 0.0, 0.0, 0.0])
    _set_view_member(view_cb, offsets, "WorldViewOriginLow", [-pre_view[0], -pre_view[1], -pre_view[2], 0.0])
    _set_view_member(view_cb, offsets, "PreViewTranslationHigh", [0.0, 0.0, 0.0, 0.0])
    _set_view_member(view_cb, offsets, "PreViewTranslationLow", pre_view + [0.0])
    _set_view_member(view_cb, offsets, "ViewTilePosition", [0.0, 0.0, 0.0, 0.0])
    _set_view_member(view_cb, offsets, "RelativeWorldCameraOriginTO", [-pre_view[0], -pre_view[1], -pre_view[2], 0.0])
    _set_view_member(view_cb, offsets, "RelativeWorldViewOriginTO", [-pre_view[0], -pre_view[1], -pre_view[2], 0.0])
    _set_view_member(view_cb, offsets, "RelativePreViewTranslationTO", pre_view + [0.0])
    _set_view_member(view_cb, offsets, "PrevPreViewTranslationHigh", [0.0, 0.0, 0.0, 0.0])
    _set_view_member(view_cb, offsets, "PrevPreViewTranslationLow", pre_view + [0.0])
    _set_view_member(view_cb, offsets, "RelativePrevPreViewTranslationTO", pre_view + [0.0])
    _set_view_member(view_cb, offsets, "ScreenPositionScaleBias", [0.5, -0.5, 0.5, 0.5])
    _set_view_member(view_cb, offsets, "ViewRectMin", [0.0, 0.0, 0.0, 0.0])
    _set_view_member(view_cb, offsets, "ViewSizeAndInvSize", [1920.0, 1080.0, 1.0 / 1920.0, 1.0 / 1080.0])
    _set_view_member(view_cb, offsets, "TanAndInvTanHalfFOV", [1.0, 1.0, 1.0, 1.0])
    _set_view_member(view_cb, offsets, "BufferSizeAndInvSize", [1920.0, 1080.0, 1.0 / 1920.0, 1.0 / 1080.0])
    _set_view_member(view_cb, offsets, "BufferBilinearUVMinMax", [0.0, 0.0, 1.0, 1.0])
    _set_view_member(view_cb, offsets, "PreExposure", [1.0])
    _set_view_member(view_cb, offsets, "OneOverPreExposure", [1.0])
    _set_view_member(view_cb, offsets, "DiffuseOverrideParameter", [0.0, 0.0, 0.0, 1.0])
    _set_view_member(view_cb, offsets, "SpecularOverrideParameter", [0.0, 0.0, 0.0, 1.0])
    _set_view_member(view_cb, offsets, "NormalOverrideParameter", [0.0, 0.0, 0.0, 1.0])
    _set_view_member(view_cb, offsets, "RoughnessOverrideParameter", [0.0, 1.0])
    _set_view_member(view_cb, offsets, "AmbientOcclusionOverrideParameter", [0.0, 1.0])
    _set_view_member(view_cb, offsets, "IndirectLightingColorScale", [1.0, 1.0, 1.0, 1.0])
    _set_view_member(view_cb, offsets, "GameTime", [t_val])
    _set_view_member(view_cb, offsets, "RealTime", [t_val])
    _set_view_member(view_cb, offsets, "DeltaTime", [t_val])
    _set_view_member(view_cb, offsets, "MaterialTextureMipBias", [0.0])
    _set_view_member(view_cb, offsets, "MaterialTextureDerivativeMultiply", [1.0])
    _set_view_member(view_cb, offsets, "MaterialMaxEmissiveValue", [65504.0])
    _set_view_member(view_cb, offsets, "ShowDecalsMask", [0.0])
    _set_view_member(view_cb, offsets, "RenderingReflectionCaptureMask", [0.0])
    _set_view_member(view_cb, offsets, "UnlitViewmodeMask", [0.0])
    _set_view_member(view_cb, offsets, "DebugViewModeMask", [0.0])
    _set_view_member(view_cb, offsets, "OutOfBoundsMask", [0.0])
    _set_view_member(view_cb, offsets, "StateFrameIndexMod8", [RawU32(0)])
    _set_view_member(view_cb, offsets, "StateFrameIndex", [RawU32(0)])
    _set_view_member(view_cb, offsets, "TwoSidedSign", [1.0])
    _set_view_member(view_cb, offsets, "CullingSign", [1.0])

    # Build vertex inputs using input_sig
    inputs = {}
    has_tc0 = any(sem == "TEXCOORD" and idx == 0 for sem, idx in ue_sig.values())
    has_col1 = any(sem == "COLOR" and idx == 1 for sem, idx in ue_sig.values())
    for reg, (sem, idx) in ue_sig.items():
        if sem == "TEXCOORD" and idx == 10:
            inputs[reg] = [1.0, 0.0, 0.0, 0.0]
        elif sem == "TEXCOORD" and idx == 11:
            inputs[reg] = [0.0, 0.0, 1.0, 1.0]
        elif sem == "TANGENTX":
            inputs[reg] = [1.0, 0.0, 0.0, 0.0]
        elif sem == "TANGENTZ":
            inputs[reg] = [0.0, 0.0, 1.0, 1.0]
        elif sem == "SV_IsFrontFace":
            inputs[reg] = [RawU32(1), RawU32(1), RawU32(1), RawU32(1)]
        elif sem == "COLOR" and idx >= 1:
            inputs[reg] = [1.0, 1.0, 1.0, 1.0]
        elif sem == "COLOR":
            inputs[reg] = [1.0, 1.0, 1.0, 1.0] if is_ui_dom else vcol
        elif sem == "TEXCOORD" and idx == 0:
            if "NiagaraSprite" in vf or "ParticleSprite" in vf:
                inputs[reg] = [1.0, 1.0, 1.0, 1.0]
            elif not is_vs and "NiagaraRibbon" in vf:
                # UE 5.9 FNiagaraRibbonVertexFactory packs ParticleColor into TEXCOORD0
                inputs[reg] = [1.0, 1.0, 1.0, 1.0]
            elif not is_vs and "NiagaraMesh" in vf:
                # NiagaraMeshVertexFactory.ush:271-272 packs TexCoords[0]=.xy and TexCoords[1]=.wz
                inputs[reg] = [u, v, v * 0.5, u * 0.5]
            else:
                inputs[reg] = [u, v, u * 0.5, v * 0.5]
        elif sem == "TEXCOORD" and idx == 1:
            if is_ui_dom:
                inputs[reg] = [u, v, u * 0.5, v * 0.5]
            elif not is_vs and "NiagaraRibbon" in vf:
                # UE 5.9 FNiagaraRibbonVertexFactory packs ribbon UVs into TEXCOORD1
                inputs[reg] = [u, v, u * 0.5, v * 0.5]
            elif "NiagaraSprite" in vf or "ParticleSprite" in vf or ("NiagaraMesh" in vf and not has_tc0):
                inputs[reg] = [u, v, 0.0, 0.0]
            elif not is_vs and "NiagaraMesh" in vf:
                inputs[reg] = [u * 0.5, v * 0.5, v * 0.25, u * 0.25]
            else:
                inputs[reg] = [u * 0.5, v * 0.5, u * 0.25, v * 0.25]
        elif sem == "TEXCOORD" and idx == 2:
            if "NiagaraRibbon" in vf:
                inputs[reg] = [1.0, 1.0, 1.0, 1.0]
            elif is_ui_dom or ("NiagaraMesh" in vf and not has_tc0):
                inputs[reg] = [u * 0.5, v * 0.5, u * 0.25, v * 0.25]
            else:
                inputs[reg] = [u * 0.25, v * 0.25, 0.0, 0.0]
        elif sem == "TEXCOORD" and idx == 3:
            inputs[reg] = [u * 0.25, v * 0.25, u * 0.25, v * 0.25]
        elif sem == "TEXCOORD" and idx == 5 and ("GPUSprite" in vf or "Particle" in vf) and not has_col1:
            inputs[reg] = [1.0, 1.0, 1.0, 1.0]
        elif sem == "TEXCOORD" and idx == 7:
            inputs[reg] = [0.0, 0.0, 0.0, 1.0]
        elif sem == "TEXCOORD" and idx in (8, 9):
            inputs[reg] = [twpos[0], twpos[1], twpos[2], 1.0]
        elif sem in ("PARTICLE_RANDOM",):
            inputs[reg] = [0.5, 0.5, 0.5, 0.5]
        elif sem == "PARTICLE_SUBUVS":
            inputs[reg] = [u, v, u * 0.5, v * 0.5]
        elif sem == "PARTICLE_DYNAMIC_PARAM":
            inputs[reg] = [1.0, 1.0, 1.0, 1.0]
        elif sem == "TEXCOORD" and idx in (12, 13):
            inputs[reg] = [u, u, u, 0.0]
        elif sem == "TEXCOORD":
            inputs[reg] = [u, v, 0.0, 0.0]
        elif sem == "SV_Position" or sem == "SV_POSITION":
            if is_pp_dom or (is_decal_dom and mat_cb_idx != 0 and view_cb_idx != 0):
                # Rasterized fullscreen/decal pass: SV_Position is a pixel center (UE5 snaps GBuffer UVs via ftou).
                inputs[reg] = [math.floor(u * 1920) + 0.5, math.floor(v * 1080) + 0.5, 0.0, 1.0]
                continue
            sv_w = 1.0 if (is_decal_dom or is_ui_dom) else 200.0
            inputs[reg] = [twpos[0], twpos[1], twpos[2], sv_w]
        elif sem == "ATTRIBUTE" and is_vs:
            if idx == 13:
                inputs[reg] = [RawU32(0x80000000), RawU32(0), RawU32(0), RawU32(0)]
            elif "GPUSprite" in vf:
                inputs[reg] = [0.0, 0.0, 0.0, 0.0]
            else:
                local_pos = [(wpos[c] - opos[c]) / oscale[c] for c in range(3)] + [1.0]
                inputs[reg] = local_pos
        elif sem in ("SV_VertexID", "SV_InstanceID") and is_vs:
            inputs[reg] = [RawU32(0), RawU32(0), RawU32(0), RawU32(0)]
        else:
            inputs[reg] = [0.0, 0.0, 0.0, 1.0]

    extra_cbs: Dict[str, dict] = {}
    if is_decal_dom and mat_cb_idx != 0 and view_cb_idx != 0:
        # FDeferredDecalPS UE5 root CB0: [0]=DecalPositionHigh, [1..4]=SvPositionToDecal, [5..7]=DecalToWorld, [9]=InvScale, [10]=DecalParams
        extra_cbs["cb0"] = {
            0: [0.0, 0.0, 0.0, 0.0],
            1: [0.0, 0.0, 2.0 / 1920.0, 0.0],
            2: [0.0, 2.0 / 1080.0, 0.0, 0.0],
            3: [0.0, 0.0, 0.0, 0.0],
            4: [0.0, -1.0, -1.0, 1.0],
            5: [1.0, 0.0, 0.0, 0.0],
            6: [0.0, 1.0, 0.0, 0.0],
            7: [0.0, 0.0, 1.0, 0.0],
            9: [1.0, 1.0, 1.0, 0.0],
            10: [1.0, 1.0, 0.0, 0.0],
        }
    elif is_ui_dom and mat_cb_idx != 0 and view_cb_idx != 0:
        # TSlateMaterialShaderPSDefault root CB0: [0]=GammaAndAlphaValues, [3]=DrawFlags
        extra_cbs["cb0"] = {
            0: [1.0, 1.0, 0.0, 1.0],
            1: [0.0, 0.0, 0.0, 0.0],
            2: [0.0, 0.0, 0.0, 0.0],
            3: [RawU32(0), RawU32(0), RawU32(0), RawU32(0)],
        }
    elif is_lf_dom and mat_cb_idx != 0 and view_cb_idx != 0:
        # FLightFunctionPS root CB0: [0].y=1.0, [1..4]=LightToWorld, [5]=(FadeDistance, DisabledBrightness, EncodeFlag, DepthFlag)
        extra_cbs["cb0"] = {
            0: [1.0, 1.0, 0.0, 0.0],
            1: [1.0, 0.0, 0.0, 0.0],
            2: [0.0, 1.0, 0.0, 0.0],
            3: [0.0, 0.0, 1.0, 0.0],
            4: [0.0, 0.0, 0.0, 1.0],
            5: [1e6, 0.0, 1.0, 0.0],
        }
    elif is_pp_dom and mat_cb_idx != 0 and view_cb_idx != 0:
        # FPostProcessMaterialPS root CB0: [0]=PostProcessInput_0 UVViewportMin/Size, [1]=UVBilinearMin/Max, [10]=Output ViewportMin/SizeInverse
        extra_cbs["cb0"] = {
            0: [0.0, 0.0, 1.0, 1.0],
            1: [0.0, 0.0, 1.0, 1.0],
            10: [RawU32(0), RawU32(0), 1.0 / 1920.0, 1.0 / 1080.0],
        }

    for k_str, ub_name in (ub_map or {}).items():
        if not str(k_str).isdigit():
            continue
        cb_key = f"cb{k_str}"
        if ub_name == "Primitive":
            # UE5 FPrimitiveUniformShaderParameters.h:20-64
            extra_cbs[cb_key] = {
                0: [RawU32(0x00008000), RawU32(0), RawU32(0), RawU32(0)],
                1: [0.0, 0.0, 0.0, 0.0],
                2: [oscale[0], 0.0, 0.0, 0.0],
                3: [0.0, oscale[1], 0.0, 0.0],
                4: [0.0, 0.0, oscale[2], 0.0],
                5: opos + [1.0],
                6: [1.0 / oscale[0], 0.0, 0.0, 0.0],
                7: [0.0, 1.0 / oscale[1], 0.0, 0.0],
                8: [0.0, 0.0, 1.0 / oscale[2], 0.0],
                9: [-opos[i] / oscale[i] for i in range(3)] + [1.0],
                22: [1.0 / oscale[i] for i in range(3)] + [100.0],
                23: [0.0, 0.0, 0.0, 100.0],
                24: opos + [0.0],
                25: [0.0, 0.0, 0.0, 0.0],
                26: opos + [0.0],
                27: [0.0, 1.0, 0.0, 0.0],
                28: oscale + [1.0],
                40: [0.0, 0.0, -1.0, 0.0],
            }
        elif ub_name == "LocalVF":
            extra_cbs[cb_key] = {
                0: [RawU32(0), RawU32(2), RawU32(0), RawU32(0)],
            }
        elif ub_name in ("NiagaraMeshVF", "NiagaraSpriteVF", "NiagaraRibbonVF"):
            vf_cb = {i: [RawU32(0xFFFFFFFF)] * 4 for i in range(30)}
            vf_cb[1] = [0.0, 0.0, 1.0, 0.0]
            vf_cb[16] = [0.0, 0.0, 0.0, 0.0]
            vf_cb[23] = [RawU32(0xFFFFFFFF), RawU32(2), RawU32(0), RawU32(0)]
            vf_cb[29] = [1.0, 1.0, 1.0, 1.0]
            extra_cbs[cb_key] = vf_cb
        elif ub_name == "EmitterUniforms":
            extra_cbs[cb_key] = {i: [1.0, 1.0, 0.0, 0.0] if i == 7 else [0.0, 0.0, 0.0, 0.0] for i in range(12)}
        elif ub_name in (
            "InstanceCulling", "Pass", "TranslucentBasePass", "OpaqueBasePass", "EmitterDynamicUniforms",
            "ReflectionCaptureSM5", "MobileBasePass", "MobileOpaqueBasePass", "MobileTranslucentBasePass",
        ):
            extra_cbs[cb_key] = {}

    for zi in (zero_cb_idxs or []):
        extra_cbs.setdefault(f"cb{zi}", {})

    struct_buffers, typed_buffers = _build_ue5_vs_resources(asm_text, opos, oscale, u, v, vcol) if is_vs and asm_text else ({}, {})
    if (not is_vs) and asm_text:
        for ln in asm_text.splitlines():
            m_pt = re.match(r'^\s*dcl_resource_texture2d\s+\(uint[^)]*\)\s+(t\d+)\s*$', ln)
            if m_pt:
                typed_buffers[m_pt.group(1)] = lambda idx, dst, sw: [RawU32(0x00400000)] * 4

    return {
        "inputs": inputs,
        "view_cb": view_cb,
        "extra_cbs": extra_cbs,
        "struct_buffers": struct_buffers,
        "typed_buffers": typed_buffers,
        "obj_pos": opos,
        "obj_scale": oscale,
        "sample_fn": lambda tb, su, sv, is_vs_arg=is_vs, ov=None, fn=pak_env["sample_fn"], m=tex_slots: fn(
            tb, su, sv, is_vs_arg, m if ov is None else ov
        ),
        "wpos": wpos,
        "cam": cam,
        "time": t_val,
        "vcol": vcol,
        "uv0": pak_env["uv0"],
        "uv2": pak_env["uv2"],
        "uv4": pak_env["uv4"],
    }


def _make_ue5_vm(
    asm_text: str,
    mat_cb_idx: int,
    view_cb_idx: int,
    eval_slots: List[List[float]],
    base_mat: dict,
    mpc_cb_slots: Optional[Dict[str, int]] = None,
    is_vs: bool = False,
) -> Tuple[dict, DxbcVM]:
    sig, insts, icb_rows = parse_asm(asm_text.splitlines(), return_icb=True)
    vm_mat = dict(base_mat)
    vm_mat["_is_ue5"] = True
    if is_vs:
        vm_mat["VsMaterialCbSlot"] = mat_cb_idx
        vm_mat["VsViewCbSlot"] = view_cb_idx
        vm_mat["VsMpcCbSlots"] = dict(mpc_cb_slots or {})
        vm_mat["VsMpcCbSlot"] = -1
    else:
        vm_mat["PsMaterialCbSlot"] = mat_cb_idx
        vm_mat["PsViewCbSlot"] = view_cb_idx
        vm_mat["PsMpcCbSlots"] = dict(mpc_cb_slots or {})
        vm_mat["PsMpcCbSlot"] = -1
    vm_mat["EvaluatedCbSlots"] = eval_slots
    return sig, DxbcVM(vm_mat, sig, insts, is_vs=is_vs, icb_rows=icb_rows)


def _make_wrapped_sample_fn(base_fn, slots_map: dict, clamp_names: set, default_is_vs: bool = False, textures_meta: Optional[dict] = None):
    """Wrap UVs mod 1.0 on WRAP samplers using a continuous periodic torus function so f(1-eps)==f(0) like GPU WRAP hardware."""
    tmeta = textures_meta or {}
    tau = 2.0 * math.pi
    def _is_nrm(t_key: str) -> bool:
        meta = tmeta.get(t_key)
        if isinstance(meta, dict):
            return "Normalmap" in str(meta.get("CompressionSettings", ""))
        low = t_key.lower()
        return low.endswith("_n") or low.endswith("_normal") or "_n." in low
    def _fn(tb, su, sv, is_vs_arg=default_is_vs, ov=None):
        m = slots_map if ov is None else ov
        t_name = m.get(tb, tb)
        if t_name not in clamp_names:
            # Evaluate base_fn only when it is a special scene/override sampler; standard WRAP uses periodic torus harmonics.
            if str(t_name).startswith("__"):
                su = su - math.floor(su)
                sv = sv - math.floor(sv)
                return base_fn(tb, su, sv, is_vs_arg, m)
            t_id = sum((idx + 1) * ord(ch) for idx, ch in enumerate(t_name)) * 0.37
            if _is_nrm(t_name):
                nx = 0.35 * math.sin(tau * su + t_id * 0.1)
                ny = 0.35 * math.cos(tau * sv + t_id * 0.2)
                nz = math.sqrt(max(0.0, 1.0 - nx * nx - ny * ny))
                return [nx * 0.5 + 0.5, ny * 0.5 + 0.5, nz * 0.5 + 0.5, 0.8]
            r = 0.15 + 0.7 * (math.sin(2.0 * tau * su + t_id * 0.1) * 0.5 + 0.5)
            g = 0.15 + 0.7 * (math.cos(2.0 * tau * sv + t_id * 0.2) * 0.5 + 0.5)
            b = 0.15 + 0.7 * (math.sin(tau * (su + sv) + t_id) * 0.5 + 0.5)
            return [r, g, b, 0.8]
        su = max(0.0, min(1.0, su))
        sv = max(0.0, min(1.0, sv))
        return base_fn(tb, su, sv, is_vs_arg, m)
    return _fn


def parse_hlsl_report_sections(report_path: str) -> Dict[str, str]:
    txt = open(report_path, encoding="utf-8", errors="ignore").read()
    sections = {}
    cur_name = None
    cur_lines = []
    for ln in txt.splitlines():
        m = re.match(r'^====\s*(.+?)\s*====$', ln.strip())
        if m:
            if cur_name is not None:
                sections[cur_name] = "\n".join(cur_lines)
            cur_name = m.group(1)
            cur_lines = []
        elif cur_name is not None:
            cur_lines.append(ln)
    if cur_name is not None:
        sections[cur_name] = "\n".join(cur_lines)
    return sections


def compare_live(audit_or_report_path: str, verbose: bool = True) -> Tuple[float, str]:
    """Compare Fortnite Pak SM5 DXBC vs real UE 5.9 compiled SM5 DXBC from *_audit.json or *_hlslreport.txt."""
    if audit_or_report_path.endswith("_hlslreport.txt"):
        audit_path = audit_or_report_path[: -len("_hlslreport.txt")] + "_audit.json"
    else:
        audit_path = audit_or_report_path
    if not os.path.exists(audit_path):
        return 999.0, f"missing audit json: {audit_path}"

    audit = json.load(open(audit_path, encoding="utf-8"))
    if audit.get("CompileErrors"):
        return 999.0, f"UE5 compile error: {audit['CompileErrors'][0]}"
    pak_path = audit.get("PakMatJsonPath", "")
    ps_asm_path = audit.get("UePsAsmPath", "")
    hlsl_path = audit.get("UeHlslPath", "")
    if not pak_path or not os.path.exists(pak_path) or not ps_asm_path or not os.path.exists(ps_asm_path):
        return 999.0, "missing pak json or ue_ps.asm"

    pak_mat = json.load(open(pak_path, encoding="utf-8"))
    ue_ps_asm = open(ps_asm_path, encoding="utf-8", errors="ignore").read()
    ue_hlsl = open(hlsl_path, encoding="utf-8", errors="ignore").read() if hlsl_path and os.path.exists(hlsl_path) else ""

    pak_ps_asm_raw = pak_mat.get("PixelShaderAsm", "")
    if not pak_ps_asm_raw:
        return 999.0, "missing PixelShaderAsm in pak json"
    remap = dict(pak_mat["ViewCbRemap"]) if pak_mat.get("ViewCbRemap") else None
    if remap and remap.get("139") == 140 and remap.get("141") == 142 and "140" not in remap:
        remap["140"] = 141
    elif (not remap or remap.get("129") == 134) and str(pak_mat.get("EngineVersion", "")) == "GAME_UE4_23":
        remap = {
            "40": 44, "41": 45, "42": 46, "43": 47,
            "59": 67, "60": 67, "62": 70,
            "121": 129, "122": 130,
            "126": 136, "127": 137, "128": 138,
            "129": 139, "130": 140, "131": 141,
            "132": 142, "133": 143, "134": 144, "135": 145,
        }
    eng_ver_live = str(pak_mat.get("EngineVersion", ""))
    pak_ps_asm = _apply_view_cb_remap(pak_ps_asm_raw, int(pak_mat.get("PsViewCbSlot", -1)), remap, eng_ver_live)
    if remap and pak_mat.get("VertexShaderAsm"):
        pak_mat = dict(pak_mat)
        pak_mat["VertexShaderAsm"] = _apply_view_cb_remap(pak_mat["VertexShaderAsm"], int(pak_mat.get("VsViewCbSlot", -1)), remap, eng_ver_live)

    pak_sig, pak_insts, pak_icb = parse_asm(pak_ps_asm.splitlines(), return_icb=True)
    pak_vm = DxbcVM(pak_mat, pak_sig, pak_insts, icb_rows=pak_icb)

    ps_eval_slots, vs_eval_slots = _eval_ue_preshader_cb(
        ue_hlsl,
        audit.get("UeScalarParams", {}),
        audit.get("UeVectorParams", {}),
        int(audit.get("UePreshaderFloat4Count", 0)),
        audit.get("UeVsCompactionSegments", []),
        pak_mat=pak_mat,
    )

    view_offsets = audit.get("ViewCbOffsets", {})
    ps_ub_map = audit.get("PsUniformBuffers", {})
    dom = str(audit.get("MaterialDomain", ""))
    ps_mat_cb, ps_view_cb, ps_tex_slots, ps_mpc_slots, ps_zero_cbs = _parse_ue5_dxbc_cbs_and_tex(
        ue_ps_asm, ue_hlsl, audit.get("UeTextures2D", []), ps_ub_map, int(audit.get("PsMaterialCbIndex", -1)),
        pak_mat, view_offsets, is_vs=False, srvs=audit.get("PsSrvs", []), domain=dom,
    )
    ue_ps_sig, ue_ps_vm = _make_ue5_vm(ue_ps_asm, ps_mat_cb, ps_view_cb, ps_eval_slots, pak_mat, ps_mpc_slots, is_vs=False)

    # Augment Pak PsTextureSlots with canonical SceneDepth/SceneColor mappings so both sides read identical engine buffers
    pak_tex_map = dict(pak_mat.get("PsTextureSlots", {}))
    pak_scene_tex = _detect_scene_textures(
        pak_ps_asm, int(pak_mat.get("PsViewCbSlot", 0)), 65, (66,), 135, set(pak_tex_map.keys()),
        pp_cb_idx=0 if "PostProcess" in dom else -1, screen_to_tw_slots=(44, 45, 46, 47),
    )
    pak_tex_map.update(pak_scene_tex)
    # UE4 binds PostProcessInput0 as a loose texture. A single loose input
    # with the input-0 viewport transform corresponds to UE5's scene color.
    loose_inputs = pak_mat.get("PsLooseTextureRegs") or []
    if ("PostProcess" in dom and len(loose_inputs) == 1
            and "cb0[5]" in pak_ps_asm and "cb0[4]" in pak_ps_asm):
        pak_tex_map.setdefault(loose_inputs[0], "__SceneColorTexture__")
    clamp_names = {"__SceneDepthTexture__", "__SceneColorTexture__", "__SceneWorldNormal__"}
    for t_slot, sampler_src in pak_mat.get("PsTextureSamplerSources", {}).items():
        if "Clamp" in str(sampler_src):
            t_name = pak_tex_map.get(t_slot, "")
            if t_name:
                clamp_names.add(t_name)

    # Optional separate Decal Emissive pass (UE5 DBuffer + Emissive split)
    ue_em_vm = None
    ue_em_sig = {}
    em_path = audit.get("UeDecalEmissiveAsmPath", "")
    if em_path and os.path.exists(em_path):
        ue_em_asm = open(em_path, encoding="utf-8", errors="ignore").read()
        em_ub_map = audit.get("DecalEmissiveUniformBuffers", {})
        em_mat_cb, em_view_cb, em_tex_slots, em_mpc_slots, em_zero_cbs = _parse_ue5_dxbc_cbs_and_tex(
            ue_em_asm, ue_hlsl, audit.get("UeTextures2D", []), em_ub_map, int(audit.get("DecalEmissiveMaterialCbIndex", -1)), pak_mat, view_offsets, is_vs=False
        )
        ue_em_sig, ue_em_vm = _make_ue5_vm(ue_em_asm, em_mat_cb, em_view_cb, ps_eval_slots, pak_mat, em_mpc_slots, is_vs=False)

    bm = str(audit.get("BlendMode", ""))
    sm = str(audit.get("ShadingModel", ""))
    dom = str(audit.get("MaterialDomain", ""))
    connected = set(audit.get("ConnectedOutputs", []))
    is_ui = "MD_UI" in dom or "MD_PostProcess" in dom or "MD_LightFunction" in dom
    is_decal = "MD_DeferredDecal" in dom
    is_translucent = ("Translucent" in bm or "Additive" in bm or "AlphaComposite" in bm or "Modulate" in bm) and not is_ui and not is_decal
    is_unlit = ("Unlit" in sm) or is_ui
    is_masked = "Masked" in bm
    is_rvt_out = str(pak_mat.get("PsShaderType", "")).startswith("TVirtualTexturePSBaseColorNormalSpecular")
    is_gbuffer = (not is_translucent and not is_unlit and not is_decal and not is_rvt_out)

    # Optional live VS/WPO verification
    ue_vs_vm = None
    ue_vs_sig = {}
    ue_vs_asm = ""
    vs_sv_out = "o5"
    vs_ub_map = audit.get("VsUniformBuffers", {})
    vs_tex_slots: Dict[str, str] = {}
    vs_mat_cb, vs_view_cb, vs_mpc_slots, vs_zero_cbs = -1, -1, {}, set()
    pak_vs_tex_map = dict(pak_mat.get("VsTextureSlots", {}))
    vs_clamp_names = set(clamp_names)
    for t_slot, sampler_src in pak_mat.get("VsTextureSamplerSources", {}).items():
        if "Clamp" in str(sampler_src):
            t_name = pak_vs_tex_map.get(t_slot, "")
            if t_name:
                vs_clamp_names.add(t_name)
    vs_asm_path = audit.get("UeVsAsmPath", "")
    has_wpo_out = ("WPO" in connected or "WorldPositionOffset" in connected)
    if (
        not is_ui
        and vs_asm_path
        and os.path.exists(vs_asm_path)
        and pak_mat.get("VertexShaderAsm")
        and "TSlate" not in str(audit.get("UeVsShaderType", ""))
    ):
        ue_vs_asm = open(vs_asm_path, encoding="utf-8", errors="ignore").read()
        vs_mat_cb, vs_view_cb, vs_tex_slots, vs_mpc_slots, vs_zero_cbs = _parse_ue5_dxbc_cbs_and_tex(
            ue_vs_asm, ue_hlsl, audit.get("UeTextures2D", []), vs_ub_map, int(audit.get("VsMaterialCbIndex", -1)),
            pak_mat, view_offsets, is_vs=True, srvs=audit.get("VsSrvs", []), domain=dom,
        )
        ue_vs_sig, ue_vs_vm = _make_ue5_vm(ue_vs_asm, vs_mat_cb, vs_view_cb, vs_eval_slots, pak_mat, vs_mpc_slots, is_vs=True)
        for ln in ue_vs_asm.splitlines():
            s = ln.strip()
            if s.startswith("dcl_output_siv") and "position" in s:
                vs_sv_out = s.split()[1].split(".")[0].split(",")[0]
                break

    max_err = 0.0
    worst = ""

    def rec(tag: str, a: float, b: float, sidx: int, quant_tol: float = 0.0):
        nonlocal max_err, worst
        e = _rel_diff(a, b)
        if quant_tol > 0.0 and abs(a - b) <= quant_tol:
            e = 0.0
        if e > max_err:
            max_err = e
            worst = f"{tag}@s{sidx}: PAK={a:.4f} UE5={b:.4f}"

    # UE4 stores distant skylight in a one-texel LUT, UE5 in a float4 SRV.
    sky_lut = re.search(r'sample_l_indexable\(texture2d\).*?l\(0\.50*, 0\.50*, 0\.0+, 0\.0+\), (t\d+)\.', pak_ps_asm)
    sky_buffer = re.search(r'ld_indexable\(buffer\).*?l\(0, 0, 0, 0\), (t\d+)\.', ue_ps_asm)
    has_sky = 'MaterialExpressionSkyAtmosphereDistantLightScatteredLuminance(Parameters)' in ue_hlsl

    # Supply the same four Gerstner waves in each engine's native layout.
    water = re.search(r'ld_structured_indexable.*?, (t\d+)\.xyzx\s+ftoi .*\s+iadd .*l\(2, 4, 6, 0\)\s+ld_structured_indexable.*?, (t\d+)\.xyzw', pak_ps_asm)
    body_srv = re.search(r'ld_indexable\(buffer\).*?, (t\d+)\.yzwx', ue_ps_asm)
    wave_srv = re.search(r'ld_indexable\(buffer\).*?l\(0, 0, 0, 0\), (t\d+)\.xzwy', ue_ps_asm)
    waves = [[1., 0., 500., 12.], [0., 1., 320., 6.], [-0.6, 0.8, 250., 4.], [0.8, -0.6, 120., 2.]]
    for idx, pak_env in enumerate(make_test_envs(pak_mat, pak_sig)):
        pak_run_env = dict(pak_env)
        if "MD_PostProcess" in dom and int(pak_mat.get("PsMaterialCbSlot", -1)) != 0 and int(pak_mat.get("PsViewCbSlot", 0)) != 0:
            pak_run_env.setdefault("extra_cbs", {})
            pak_run_env["extra_cbs"] = dict(pak_run_env["extra_cbs"])
            pak_run_env["extra_cbs"]["cb0"] = {
                4: [0.0, 0.0, 1.0, 1.0],
                5: [1.0, 1.0, 1.0, 1.0],
                6: [0.0, 0.0, 1.0, 1.0],
                37: [RawU32(0), RawU32(0), RawU32(1920), RawU32(1080)],
                38: [1920.0, 1080.0, 1.0 / 1920.0, 1.0 / 1080.0],
            }
        elif "MD_DeferredDecal" in dom and int(pak_mat.get("PsMaterialCbSlot", -1)) != 0 and int(pak_mat.get("PsViewCbSlot", 0)) != 0:
            # UE4.27 FDeferredDecalPS root CB0: [0..3]=SvPositionToDecal, [13]=(FadeAlpha, LifetimeAge)
            pak_run_env.setdefault("extra_cbs", {})
            pak_run_env["extra_cbs"] = dict(pak_run_env["extra_cbs"])
            pak_run_env["extra_cbs"]["cb0"] = {
                0: [0.0, 0.0, 2.0 / 1920.0, 0.0],
                1: [0.0, 2.0 / 1080.0, 0.0, 0.0],
                2: [0.0, 0.0, 0.0, 0.0],
                3: [0.0, -1.0, -1.0, 1.0],
                4: [1.0, 0.0, 0.0, 0.0],
                5: [0.0, 1.0, 0.0, 0.0],
                6: [0.0, 0.0, 1.0, 0.0],
                13: [1.0, 1.0, 0.0, 0.0],
                14: [1.0, 1.0, 0.0, 0.0],
            }
        if is_rvt_out and "view_cb" in pak_run_env:
            vcb = dict(pak_run_env["view_cb"])
            vcb[223] = [1.0, 1.0, 1.0, 1.0]
            vcb[225] = [0.0, 0.0, 0.0, 0.0]
            pak_run_env["view_cb"] = vcb
        if water:
            pak_run_env['struct_buffers'] = {water[1]: {0: [0., 4., 200., 0.]},
                                             water[2]: {2*i: w for i, w in enumerate(waves)}}
        pak_run_env["sample_fn"] = _make_wrapped_sample_fn(pak_env["sample_fn"], pak_tex_map, clamp_names, False)
        p_out = pak_vm.run(pak_run_env)
        u_env = _build_ue5_env(pak_env, audit, ue_ps_sig, ps_tex_slots, ps_ub_map, ps_mat_cb, ps_view_cb, pak_mat, ps_zero_cbs, is_vs=False, asm_text=ue_ps_asm)
        u_env["sample_fn"] = _make_wrapped_sample_fn(pak_env["sample_fn"], ps_tex_slots, clamp_names, False)
        if has_sky and sky_lut and sky_buffer:
            u_env['typed_buffers'][sky_buffer[1]] = {0: pak_run_env['sample_fn'](sky_lut[1], 0.5, 0.5)}
        if water and body_srv and wave_srv and 'View.WaterIndirection' in ue_hlsl:
            u_env['typed_buffers'][body_srv[1]] = {0: [0., 0., 4., 200.]}
            u_env['typed_buffers'][wave_srv[1]] = {0: [0., 1., 0., 0.], **{1+2*i: w for i, w in enumerate(waves)}}
        u_out = ue_ps_vm.run(u_env)

        if is_rvt_out:
            pa = max(p_out.get("o0", [0,0,0,1])[3], 1e-4)
            inv_a = (1.0 / pa) if abs(p_out.get("o0", [0,0,0,1])[3] - 1.0) > 1e-4 else 1.0
            for c in range(3):
                rec(f"RVT_BaseColor[{c}]", p_out.get("o0", [0]*4)[c] * inv_a, u_out.get("o3", [0]*4)[c], idx, quant_tol=0.0021)
            rec("RVT_Specular", p_out.get("o2", [0]*4)[0] * inv_a, u_out.get("o2", [0]*4)[1], idx, quant_tol=0.0021)
            rec("RVT_Roughness", p_out.get("o2", [0]*4)[1] * inv_a, u_out.get("o2", [0]*4)[2], idx, quant_tol=0.0021)
            po1 = p_out.get("o1", [0]*4)
            po2 = p_out.get("o2", [0]*4)
            p_nrm = [(po1[0] * inv_a) * (255.0 / 127.0) - 1.0, (po1[1] * inv_a) * (255.0 / 127.0) - 1.0, (po2[2] * inv_a) * (255.0 / 127.0) - 1.0]
            uo1 = u_out.get("o1", [0]*4)
            u_nrm = [uo1[c] * 2.0 - 1.0 for c in range(3)]
            for c in range(3):
                rec(f"RVT_Normal[{c}]", p_nrm[c], u_nrm[c], idx, quant_tol=0.004)
        elif is_decal:
            # DeferredDecal: Pak may write GBuffer (o0=Emissive, o1=Metallic/Spec/Rough, o2=BaseColor) or 4 targets or SceneColor only.
            # UE5 DBuffer writes (o0=BaseColor, o1=WorldNormal, o2=Metallic/Spec/Rough) + FDeferredDecalEmissivePS writes o0=(Emissive, Opacity).
            u_em_out = None
            if ue_em_vm is not None:
                em_env = _build_ue5_env(pak_env, audit, ue_em_sig, em_tex_slots, em_ub_map, em_mat_cb, em_view_cb, pak_mat, em_zero_cbs, is_vs=False, asm_text=ue_em_asm)
                em_env["sample_fn"] = _make_wrapped_sample_fn(pak_env["sample_fn"], em_tex_slots, clamp_names, False)
                u_em_out = ue_em_vm.run(em_env)

            em_vec = (u_em_out.get("o0") if u_em_out is not None else None) or u_out.get("o0", [0.0] * 4)
            if "EmissiveColor" in connected:
                for c in range(3):
                    rec(f"DecalEmissive[{c}]", p_out.get("o0", [0]*4)[c], em_vec[c], idx)
            if "Opacity" in connected:
                ue_op = u_em_out.get("o0", [0]*4)[3] if u_em_out is not None else u_out.get("o0", [0]*4)[3]
                rec("DecalOpacity", p_out.get("o0", [0]*4)[3], ue_op, idx)
            if "o2" in p_out or "o3" in p_out:
                pak_has_4 = ("o3" in p_out and any(abs(x) > 1e-6 for x in p_out["o3"][:3])) or ("Normal" in connected)
                pak_bc = p_out.get("o3" if pak_has_4 else "o2", [0]*4)
                pak_msr = p_out.get("o2" if pak_has_4 else "o1", [0]*4)
                if "BaseColor" in connected:
                    for c in range(3):
                        rec(f"DecalBaseColor[{c}]", pak_bc[c], u_out.get("o0", [0]*4)[c], idx, quant_tol=0.002)
                if "Metallic" in connected:
                    rec("DecalMetallic", pak_msr[0], u_out.get("o2", [0]*4)[0], idx, quant_tol=0.004)
                if "Specular" in connected:
                    rec("DecalSpecular", pak_msr[1], u_out.get("o2", [0]*4)[1], idx, quant_tol=0.004)
                if "Roughness" in connected:
                    rec("DecalRoughness", pak_msr[2], u_out.get("o2", [0]*4)[2], idx, quant_tol=0.004)
                if "Normal" in connected and pak_has_4:
                    for c in range(3):
                        rec(f"DecalNormal[{c}]", p_out.get("o1", [0]*4)[c], u_out.get("o1", [0]*4)[c], idx, quant_tol=0.004)
        else:
            # UE4.27 composites SingleLayerWater inline into BasePass o0; UE5 writes o0=0 and composites in a separate pass.
            if "SingleLayerWater" not in sm:
                for c in range(3):
                    rec(f"o0[{c}]", p_out.get("o0", [0]*4)[c], u_out.get("o0", [0]*4)[c], idx)
            if (is_translucent and "Additive" not in bm) or is_ui or ("MD_PostProcess" in dom and "Opacity" in connected):
                rec("o0[3]", p_out.get("o0", [0]*4)[3], u_out.get("o0", [0]*4)[3], idx)
            if is_masked:
                pd = 1.0 if p_out.get("_discarded", [0.0])[0] > 0.5 else 0.0
                ud = 1.0 if u_out.get("_discarded", [0.0])[0] > 0.5 else 0.0
                if pd != ud:
                    rec("ClipMask", pd, ud, idx)
            for depth_key in ("oDepth", "oDepthLE", "oDepthGE"):
                if depth_key in p_out or depth_key in u_out:
                    pv = p_out.get(depth_key, p_out.get("oDepth", p_out.get("oDepthLE", p_out.get("oDepthGE", [0.0]))))[0]
                    uv = u_out.get(depth_key, u_out.get("oDepth", u_out.get("oDepthLE", u_out.get("oDepthGE", [0.0]))))[0]
                    rec("PixelDepthOffset", pv, uv, idx)
            if is_gbuffer:
                if "o3" in p_out:
                    for c in range(3):
                        rec(f"o3_BaseColor[{c}]", p_out["o3"][c], u_out.get("o3", [0]*4)[c], idx)
                    if "AmbientOcclusion" in connected:
                        rec("o3_AO", p_out["o3"][3], u_out.get("o3", [0]*4)[3], idx)
                if "o2" in p_out:
                    if "Metallic" in connected:
                        rec("o2_Metallic", p_out["o2"][0], u_out.get("o2", [0]*4)[0], idx)
                    if "Specular" in connected:
                        # UE 5.9 Substrate adds QuantizationBias * (1/255) <= 0.5/255 ~ 0.001961 on GBuffer Specular
                        rec("o2_Specular", p_out["o2"][1], u_out.get("o2", [0]*4)[1], idx, quant_tol=0.0021)
                    if "Roughness" in connected:
                        rec("o2_Roughness", p_out["o2"][2], u_out.get("o2", [0]*4)[2], idx)
                    p_sm = int(math.floor(p_out["o2"][3] * 255.0 + 0.05)) & 0xF
                    u_sm = int(math.floor(u_out.get("o2", [0]*4)[3] * 255.0 + 0.05)) & 0xF
                    if p_sm != u_sm:
                        rec("ShadingModelID", float(p_sm), float(u_sm), idx)
                if "o5" in p_out and any(abs(x) > 1e-5 for x in p_out["o5"]):
                    # UE 5.9 omits GBuffer Velocity when unneeded, shifting CustomData from o5 to o4.
                    u_cd = u_out.get("o5") if ("o5" in u_out) else u_out.get("o4", [0]*4)
                    for c in range(4):
                        rec(f"CustomData[{c}]", p_out["o5"][c], u_cd[c], idx, quant_tol=0.004)
                if "o1" in p_out and "Normal" in connected:
                    for c in range(3):
                        rec(f"o1_Normal[{c}]", p_out["o1"][c], u_out.get("o1", [0]*4)[c], idx)

        if verbose:
            print(f"Sample {idx}: PAK o0={tuple(round(x,4) for x in p_out.get('o0',[0]*4)[:4])} | UE5 o0={tuple(round(x,4) for x in u_out.get('o0',[0]*4)[:4])}")

        if ue_vs_vm is not None:
            pak_vs_env = dict(pak_env)
            pak_vs_env["sample_fn"] = _make_wrapped_sample_fn(pak_env["sample_fn"], pak_vs_tex_map, vs_clamp_names, True)
            pak_wpo = eval_vs_wpo(pak_mat, pak_vs_env)
            if pak_wpo is not None and (has_wpo_out or max(abs(x) for x in pak_wpo) > 1e-4):
                u_vs_env = _build_ue5_env(
                    pak_env, audit, ue_vs_sig, vs_tex_slots, vs_ub_map, vs_mat_cb, vs_view_cb, pak_mat, vs_zero_cbs, is_vs=True, asm_text=ue_vs_asm
                )
                u_vs_env["sample_fn"] = _make_wrapped_sample_fn(pak_env["sample_fn"], vs_tex_slots, vs_clamp_names, True)
                u_vs_out = ue_vs_vm.run(u_vs_env)
                sv = u_vs_out.get(vs_sv_out, [0.0, 0.0, 0.0, 1.0])
                pre_v = pak_env["view_cb"][70]
                twpos = [pak_env["wpos"][i] + pre_v[i] for i in range(3)]
                ue_wpo = [sv[i] - twpos[i] for i in range(3)]
                for c in range(3):
                    rec(f"WPO[{c}]", pak_wpo[c], ue_wpo[c], idx)
                if verbose:
                    print(f"         PAK WPO={tuple(round(x,4) for x in pak_wpo[:3])} | UE5 WPO={tuple(round(x,4) for x in ue_wpo[:3])}")

    if verbose:
        print(f"Live Dual-DXBC Max Error: {max_err:.6f} {worst}")
    return max_err, worst


def main():
    args = sys.argv[1:]
    if not args:
        print(__doc__)
        sys.exit(1)
    mode = "--offline-fxc"
    if args[0] in ("--offline-fxc", "--live"):
        mode = args[0]
        args = args[1:]
    is_all = False
    if args and args[0] == "--all":
        is_all = True
        args = args[1:]
    if not args:
        print(__doc__)
        sys.exit(1)

    if mode == "--offline-fxc":
        if is_all:
            root = args[0]
            fails = []
            passes = 0
            for name in sorted(os.listdir(root)):
                sub = os.path.join(root, name)
                if not os.path.isdir(sub):
                    continue
                try:
                    err, detail = compare_offline_fxc(sub, verbose=False)
                except Exception as ex:
                    err, detail = 999.0, str(ex).splitlines()[0]
                if err < 0:
                    continue
                if err > 1e-3:
                    fails.append((name, err, detail))
                else:
                    passes += 1
            print(f"Dual-DXBC (PAK vs FXC SM5) {passes + len(fails)} materials: {passes} PASS, {len(fails)} DIFF")
            for name, err, detail in sorted(fails, key=lambda x: -x[1]):
                print(f"  FAIL {name}: max_err={err:.4f} | {detail}")
        else:
            compare_offline_fxc(args[0], verbose=True)
    else:
        if is_all:
            root = args[0]
            fails = []
            passes = 0
            for fname in sorted(os.listdir(root)):
                if not fname.endswith("_audit.json"):
                    continue
                mname = fname[:-len("_audit.json")]
                fpath = os.path.join(root, fname)
                try:
                    err, detail = compare_live(fpath, verbose=False)
                except Exception as ex:
                    err, detail = 999.0, str(ex).splitlines()[0]
                if err > 1e-3:
                    fails.append((mname, err, detail))
                else:
                    passes += 1
            print(f"Live UE5 Dual-DXBC (PAK vs UE 5.9 SM5) {passes + len(fails)} materials: {passes} PASS, {len(fails)} DIFF")
            for name, err, detail in sorted(fails, key=lambda x: -x[1]):
                print(f"  FAIL {name}: max_err={err:.4f} | {detail}")
        else:
            compare_live(args[0], verbose=True)


if __name__ == "__main__":
    main()
