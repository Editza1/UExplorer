#!/usr/bin/env python3
"""
Verifies DXBC pixel_shader.asm against UExplorerShaderTranslator.cpp's translation rules
by executing both on identical test inputs and reporting any numerical/structural divergence.

Usage:
  python tools/verify_material.py <material_export_dir>
"""
import sys
import os
import json
import math
import re
from dataclasses import dataclass
from typing import Any, Dict, List, Optional, Tuple


SWIZ_MAP = {'x': 0, 'y': 1, 'z': 2, 'w': 3, 'r': 0, 'g': 1, 'b': 2, 'a': 3}
CH_NAMES = "xyzw"


def split_reg_swizzle(op: str) -> Tuple[str, str]:
    op = op.strip()
    close_br = op.rfind(']')
    if close_br != -1:
        dot = op.find('.', close_br)
        if dot == -1:
            return op, ""
        return op[:dot], op[dot + 1:]
    sp = op.find(' ')
    if sp != -1:
        op = op[:sp]
    idx = op.find('.')
    if idx == -1:
        return op, ""
    return op[:idx], op[idx + 1:]


class RawU32:
    __slots__ = ("val",)
    def __init__(self, val: int):
        self.val = int(val) & 0xFFFFFFFF


def _f2u(f: float) -> int:
    import struct
    if not math.isfinite(f):
        f = 3.4e38 if f > 0 else (-3.4e38 if f < 0 else 0.0)
    else:
        f = max(-3.4e38, min(3.4e38, float(f)))
    return struct.unpack("<I", struct.pack("<f", f))[0]


def _u2f(u: int) -> float:
    import struct
    return struct.unpack("<f", struct.pack("<I", int(u) & 0xFFFFFFFF))[0]


def _u2i(u: int) -> int:
    u &= 0xFFFFFFFF
    return u - 0x100000000 if (u & 0x80000000) else u


def _to_u32_vec(seq) -> List[int]:
    out = []
    for x in seq[:4]:
        out.append(x.val if isinstance(x, RawU32) else _f2u(float(x)))
    while len(out) < 4:
        out.append(out[-1] if out else 0)
    return out


_PRECISE_BEFORE_PAREN_RE = re.compile(r'\s*\[precise(?:\([^)]*\))?\]\s*(?=\()')
_PRECISE_RE = re.compile(r'\s*\[precise(?:\([^)]*\))?\]\s*')


def compute_eff_swizzle(swiz: str, dst_mask: str = "", opcode: str = "") -> str:
    if not swiz:
        return ""
    if len(swiz) == 4:
        if opcode == "dp2" or opcode.startswith("sample"):
            return swiz[:2]
        if opcode == "dp3":
            return swiz[:3]
        if opcode != "dp4" and dst_mask and len(dst_mask) < 4:
            out = []
            for ch in dst_mask:
                lane = SWIZ_MAP.get(ch, 0)
                out.append(swiz[lane] if lane < len(swiz) else CH_NAMES[lane])
            return "".join(out)
    return swiz


def parse_asm(lines: List[str], return_icb: bool = False):
    input_sig = {}
    in_sig = False
    insts = []
    past_dcl = False
    icb_rows = []
    icb_raw_rows = []
    in_icb = False

    for raw in lines:
        line = raw.strip()
        if not line:
            continue
        if in_icb or line.lower().startswith("dcl_immediateconstantbuffer"):
            in_icb = True
            for m_row in re.finditer(r"\{([^{}]+)\}", line):
                parts = [p.strip() for p in m_row.group(1).split(",") if p.strip()]
                if len(parts) >= 4:
                    icb_raw_rows.append(parts[:4])
            if line.endswith("}") and not line.endswith("},"):
                in_icb = False
                icb_has_float = any(
                    ("." in t or "e" in t.lower() or "INF" in t.upper() or "NAN" in t.upper() or "IND" in t.upper())
                    for row in icb_raw_rows for t in row if not t.lower().startswith("0x")
                )
                for row in icb_raw_rows:
                    row_u = []
                    for tok in row:
                        if tok.lower().startswith("0x"):
                            row_u.append(int(tok, 16) & 0xFFFFFFFF)
                        elif icb_has_float:
                            tu = tok.upper()
                            if "NAN" in tu or "IND" in tu:
                                row_u.append(_f2u(float("nan")))
                            elif "INF" in tu:
                                row_u.append(_f2u(float("-inf") if tu.startswith("-") else float("inf")))
                            else:
                                row_u.append(_f2u(float(tok)))
                        else:
                            row_u.append(int(tok) & 0xFFFFFFFF)
                    icb_rows.append(row_u)
                icb_raw_rows = []
            continue
        if "Input signature:" in line:
            in_sig = True
            continue
        if in_sig:
            if "Output signature:" in line or line.startswith("ps_") or line.startswith("vs_"):
                in_sig = False
            elif line.startswith("//"):
                parts = line[2:].split()
                if len(parts) >= 5 and parts[0] not in ("Name", "----", "--------------------"):
                    # Name Index Mask Register SysValue Format Used
                    name = parts[0]
                    try:
                        sem_idx = int(parts[1])
                        reg_idx = int(parts[3])
                        input_sig[f"v{reg_idx}"] = (name, sem_idx)
                    except ValueError:
                        pass
            continue

        if line.startswith("//") or line.startswith("ps_") or line.startswith("vs_") or line.startswith("dcl_"):
            continue

        line = _PRECISE_BEFORE_PAREN_RE.sub('', line)
        line = _PRECISE_RE.sub(' ', line).strip()
        if not line:
            continue

        # Parse instruction
        depth_p = 0
        sp = -1
        for idx_c, ch_c in enumerate(line):
            if ch_c == '(':
                depth_p += 1
            elif ch_c == ')':
                depth_p -= 1
            elif ch_c in (' ', '\t') and depth_p == 0:
                sp = idx_c
                break
        head = line if sp == -1 else line[:sp]
        rest = "" if sp == -1 else line[sp + 1:].strip()

        paren = head.find('(')
        opcode = head if paren == -1 else head[:paren]
        b_sat = False
        if opcode.endswith("_sat"):
            b_sat = True
            opcode = opcode[:-4]

        # Split args respecting l(...)
        args = []
        cur = []
        depth = 0
        for ch in rest:
            if ch == '(':
                depth += 1
            elif ch == ')':
                depth -= 1
            if ch == ',' and depth == 0:
                args.append("".join(cur).strip())
                cur = []
            else:
                cur.append(ch)
        if cur:
            args.append("".join(cur).strip())

        insts.append((opcode, b_sat, args, line))

    if return_icb:
        return input_sig, insts, icb_rows
    return input_sig, insts


class DxbcVM:
    def __init__(self, mat: dict, input_sig: dict, insts: list, is_vs: bool = False, icb_rows: Optional[List[List[int]]] = None):
        self.mat = mat
        self.input_sig = input_sig
        self.insts = insts
        self.icb_rows = icb_rows or []
        self.prim_stride = 44 if (mat and mat.get("_is_ue5")) else 36
        if self.prim_stride == 36:
            # Prefer the exact GPUScene stride constant emitted in the shader before falling back to EngineVersion
            for _op, _sat, _args, _raw in self.insts:
                if _op in ("imul", "imad") and len(_args) >= 4:
                    _toks = []
                    for _a in _args[2:]:
                        _a = _a.strip()
                        if _a.startswith("l(") and _a.endswith(")"):
                            _toks.extend(t.strip() for t in _a[2:-1].split(","))
                    _hit = next((int(t) for t in _toks if t in ("37", "41", "44")), None)
                    if _hit is not None:
                        self.prim_stride = _hit
                        break
            if self.prim_stride == 36:
                _eng = str(mat.get("EngineVersion", "")) if mat else ""
                if "UE5_0" in _eng:
                    self.prim_stride = 37
                elif "UE5_1" in _eng or "UE5_2" in _eng:
                    self.prim_stride = 41
                elif any(v in _eng for v in ("UE5_3", "UE5_4", "UE5_5", "UE5_6", "UE5_7", "UE5_8", "UE5_9")):
                    self.prim_stride = 44
        self.is_vs = is_vs
        if is_vs:
            self.mat_cb = f"cb{mat.get('VsMaterialCbSlot', 2)}"
            vs_v = mat.get('VsViewCbSlot', 0)
            self.view_cb = f"cb{vs_v}" if vs_v >= 0 else "__none_cb__"
            mpc_slots = mat.get("VsMpcCbSlots", {})
            if not mpc_slots and mat.get("VsMpcCbSlot", -1) >= 0:
                mpc_slots = {f"cb{mat['VsMpcCbSlot']}": 0}
        else:
            self.mat_cb = f"cb{mat.get('PsMaterialCbSlot', 1)}"
            ps_v = mat.get('PsViewCbSlot', 0)
            self.view_cb = f"cb{ps_v}" if ps_v >= 0 else "__none_cb__"
            mpc_slots = mat.get("PsMpcCbSlots", {})
            if not mpc_slots and mat.get("PsMpcCbSlot", -1) >= 0:
                mpc_slots = {f"cb{mat['PsMpcCbSlot']}": 0}
        self.eval_cb = mat.get("EvaluatedCbSlots", [])
        self.mpc_cbs = {}
        mpcs = mat.get("ParameterCollections", [])
        for cb_key, mpc_idx in mpc_slots.items():
            if 0 <= mpc_idx < len(mpcs):
                mpc_path = mpcs[mpc_idx].get("MpcJson", "")
                if mpc_path and os.path.exists(mpc_path):
                    mpc_data = json.load(open(mpc_path))
                    sc = [float(s.get("Value", 0.0)) for s in mpc_data.get("ScalarParameters", [])]
                    slots = []
                    for i in range(0, len(sc), 4):
                        chunk = sc[i:i+4]
                        while len(chunk) < 4:
                            chunk.append(0.0)
                        slots.append(chunk)
                    for v in mpc_data.get("VectorParameters", []):
                        val = list(v.get("Value", [0.0, 0.0, 0.0, 0.0]))
                        while len(val) < 4:
                            val.append(0.0)
                        slots.append(val[:4])
                    self.mpc_cbs[cb_key] = slots

        self.else_of = {}
        self.endif_of = {}
        self.endloop_of = {}
        self.loop_of = {}
        self.endswitch_of = {}
        stack = []
        for idx, (op, _, _, _) in enumerate(self.insts):
            if op in ("if_nz", "if_z"):
                stack.append(("if", idx, None))
            elif op == "else":
                if stack and stack[-1][0] == "if":
                    _, if_i, _ = stack.pop()
                    self.else_of[if_i] = idx
                    stack.append(("if", if_i, idx))
            elif op == "endif":
                if stack and stack[-1][0] == "if":
                    _, if_i, else_i = stack.pop()
                    self.endif_of[if_i] = idx
                    if else_i is not None:
                        self.endif_of[else_i] = idx
            elif op == "loop":
                stack.append(("loop", idx, None))
            elif op == "endloop":
                if stack and stack[-1][0] == "loop":
                    _, lp_i, _ = stack.pop()
                    self.endloop_of[lp_i] = idx
                    self.loop_of[idx] = lp_i
            elif op == "switch":
                stack.append(("switch", idx, None))
            elif op == "endswitch":
                if stack and stack[-1][0] == "switch":
                    _, sw_i, _ = stack.pop()
                    self.endswitch_of[sw_i] = idx

    def run(self, env: dict) -> Dict[str, List[float]]:
        regs_u: Dict[str, List[int]] = {}
        discarded = False
        prim_offsets: Dict[str, int] = {}

        tb_slot = 2
        tx_slot = None
        col_slot = None
        reg_kind: Dict[str, tuple] = {}
        ld_kind: Dict[int, tuple] = {}
        uv_clamp_sub = set()
        uv_clamp_off = {}
        local_vf_cb = ""

        def _reg_key(arg: str) -> str:
            b, sw = split_reg_swizzle(arg)
            return f"{b}.{sw[0]}" if sw else b

        def _clear_reg_tags(arg: str) -> None:
            b, m = split_reg_swizzle(arg)
            if not b or b.lower() == "null":
                return
            if not m or m == "xyzw":
                ks = [b, f"{b}.x", f"{b}.y", f"{b}.z", f"{b}.w"]
            else:
                ks = [f"{b}.{c}" for c in m]
            for k in ks:
                reg_kind.pop(k, None)
                uv_clamp_sub.discard(k)
                uv_clamp_off.pop(k, None)

        def _set_reg_tag(arg: str, tag: tuple) -> None:
            _clear_reg_tags(arg)
            b, m = split_reg_swizzle(arg)
            if not b or b.lower() == "null":
                return
            if not m or m == "xyzw":
                reg_kind[b] = tag
                for c in "xyzw":
                    reg_kind[f"{b}.{c}"] = tag
            else:
                for c in m:
                    reg_kind[f"{b}.{c}"] = tag

        for idx_i, item in enumerate(self.insts):
            i_op, i_args = item[0], item[2]
            if i_op == "iadd" and len(i_args) >= 3 and "[0].w" in i_args[2]:
                b_cb, _ = split_reg_swizzle(i_args[2])
                if b_cb.startswith("cb"):
                    local_vf_cb = b_cb.split("[")[0]
                _clear_reg_tags(i_args[0])
            elif i_op == "and" and len(i_args) >= 3 and "[0].x" in i_args[2]:
                b_cb, s_cb = split_reg_swizzle(i_args[2])
                if b_cb.startswith("cb") and (not local_vf_cb or b_cb.split("[")[0] == local_vf_cb) and (not s_cb or s_cb[0] == "x"):
                    _set_reg_tag(i_args[0], ("col", 0))
                else:
                    _clear_reg_tags(i_args[0])
            elif i_op == "ishl" and len(i_args) >= 3 and i_args[2].strip() == "l(1)":
                _set_reg_tag(i_args[0], ("tx", 0))
            elif i_op == "bfi" and len(i_args) >= 5 and i_args[1].strip() == "l(31)" and i_args[2].strip() == "l(1)" and i_args[4].strip() == "l(1)":
                _set_reg_tag(i_args[0], ("tz", 0))
            elif i_op == "imul" and len(i_args) >= 4 and "[0].y" in i_args[3]:
                _set_reg_tag(i_args[1], ("uv", 0))
            elif i_op == "iadd" and len(i_args) >= 3 and "[0].y" in i_args[1] and i_args[2].strip() == "l(-1)":
                _clear_reg_tags(i_args[0])
                db, dm = split_reg_swizzle(i_args[0])
                for c in (dm or "x"):
                    uv_clamp_sub.add(f"{db}.{c}")
            elif i_op == "umin" and len(i_args) >= 3:
                ik = _reg_key(i_args[1])
                lit = i_args[2].strip()
                uv_off = None
                if ik in uv_clamp_sub and lit.startswith("l(") and lit.endswith(")"):
                    inner = lit[2:-1].strip()
                    if inner.lstrip("-").isdigit():
                        uv_off = int(inner)
                _clear_reg_tags(i_args[0])
                if uv_off is not None:
                    db, dm = split_reg_swizzle(i_args[0])
                    for c in (dm or "x"):
                        uv_clamp_off[f"{db}.{c}"] = uv_off
            elif i_op == "imad" and len(i_args) >= 4 and "[0].y" in i_args[1]:
                uv_idx = uv_clamp_off.get(_reg_key(i_args[3]), 1)
                _set_reg_tag(i_args[0], ("uv", uv_idx))
            elif i_op == "ld_indexable" and len(i_args) >= 3:
                tb, ts = split_reg_swizzle(i_args[2])
                ik = _reg_key(i_args[1])
                tag = reg_kind.get(ik)
                if tb.startswith("t") and tb[1:].isdigit():
                    tn = int(tb[1:])
                    if tag and tag[0] in ("tx", "tz"):
                        tx_slot = tn
                        tb_slot = tn
                        ld_kind[idx_i] = tag
                    elif tag and tag[0] == "col":
                        col_slot = tn
                        ld_kind[idx_i] = tag
                    elif tag and tag[0] == "uv":
                        ld_kind[idx_i] = tag
                _clear_reg_tags(i_args[0])
            else:
                if i_op == "sincos" and len(i_args) >= 2 and i_args[0].lower() == "null":
                    _clear_reg_tags(i_args[1])
                elif i_args and i_op not in ("if_nz", "if_z", "else", "endif", "ret", "discard_nz", "discard_z"):
                    _clear_reg_tags(i_args[0])
        if tx_slot is None:
            tx_slot = tb_slot

        def _eval_cb_slot(expr: str) -> int:
            expr = expr.strip()
            if expr.lstrip("-").isdigit():
                return int(expr)
            total = 0
            for part in expr.replace("-", "+-").split("+"):
                p = part.strip()
                if not p:
                    continue
                if p.lstrip("-").isdigit():
                    total += int(p)
                else:
                    rb, rs = split_reg_swizzle(p.lstrip("-"))
                    vec = regs_u.get(rb, [0, 0, 0, 0])
                    lane = SWIZ_MAP.get(rs[0], 0) if rs else 0
                    val = _u2i(vec[lane])
                    total += (-val if p.startswith("-") else val)
            return max(0, total)

        def resolve_base_u32(base: str) -> List[int]:
            if base.startswith("v"):
                return _to_u32_vec(env["inputs"].get(base, [0.0, 0.0, 0.0, 1.0]))
            if base.startswith(self.mat_cb + "["):
                slot = _eval_cb_slot(base[len(self.mat_cb) + 1:-1])
                return _to_u32_vec(self.eval_cb[slot]) if slot < len(self.eval_cb) else [0, 0, 0, 0]
            if base.startswith(self.view_cb + "["):
                slot = _eval_cb_slot(base[len(self.view_cb) + 1:-1])
                return _to_u32_vec(env["view_cb"].get(slot, [0.0, 0.0, 0.0, 0.0]))
            if any(base.startswith(k + "[") for k in self.mpc_cbs):
                cb_k = base[:base.index("[")]
                slot = _eval_cb_slot(base[len(cb_k) + 1:-1])
                slots = self.mpc_cbs[cb_k]
                return _to_u32_vec(slots[slot]) if slot < len(slots) else [0, 0, 0, 0]
            extra_cbs = env.get("extra_cbs")
            if extra_cbs and "[" in base:
                cb_k = base[:base.index("[")]
                if cb_k in extra_cbs:
                    slot = _eval_cb_slot(base[len(cb_k) + 1:-1])
                    cb_map = extra_cbs[cb_k]
                    if isinstance(cb_map, dict):
                        return _to_u32_vec(cb_map.get(slot, [0.0, 0.0, 0.0, 0.0]))
                    if 0 <= slot < len(cb_map):
                        return _to_u32_vec(cb_map[slot])
                    return [0, 0, 0, 0]
            if base.startswith("cb1[") and self.mat_cb != "cb1":
                slot = _eval_cb_slot(base[4:-1])
                if slot in (3, 18):
                    return _to_u32_vec(env["obj_pos"] + [1.0])
                if slot == 5:
                    return _to_u32_vec(env["obj_pos"] + [100.0])
                if slot in (0, 1, 2):
                    vec = [0.0, 0.0, 0.0, 0.0]
                    vec[slot] = env["obj_scale"][slot]
                    return _to_u32_vec(vec)
                if slot in (6, 7, 8):
                    ax = slot - 6
                    vec = [0.0, 0.0, 0.0, 0.0]
                    vec[ax] = 1.0 / env["obj_scale"][ax]
                    return _to_u32_vec(vec)
                if slot == 9:
                    return _to_u32_vec([-env["obj_pos"][i] / env["obj_scale"][i] for i in range(3)] + [1.0])
                if slot == 20:
                    return _to_u32_vec([0.0, 1.0, 0.0, 0.0])
                if slot == 26:
                    return [0, 0, 0, 0]
                if slot == 24:
                    return _to_u32_vec([0.25, 0.25, 0.25, 0.25])
                if slot == 34:
                    return _to_u32_vec([0.0, 0.0, 0.0, 0.0])
                if slot == 114:
                    return [0, 0, 0, 0]
                return _to_u32_vec([1.0, 1.0, 1.0, 1.0])
            if base.startswith("cb2[") and self.mat_cb != "cb2":
                slot = _eval_cb_slot(base[4:-1])
                if slot == 114:
                    return [0, 0, 0, 0]
                if slot in (4, 5, 11) and self.mat_cb == "cb3" and "Niagara" in str(self.mat.get("PsVertexFactory", "")):
                    return _to_u32_vec([RawU32(0xFFFFFFFF)] * 4)
                if self.view_cb == "cb1":
                    # Pre-UE4.22 (<= 7.30): View=cb1, Primitive=cb2 (LocalToWorld=0..3, InvScale=4 or 14)
                    if slot in (0, 1, 2):
                        vec = [0.0, 0.0, 0.0, 0.0]
                        vec[slot] = env["obj_scale"][slot]
                        return _to_u32_vec(vec)
                    if slot == 3:
                        return _to_u32_vec(env["obj_pos"] + [1.0])
                    if slot in (6, 7, 8):
                        ax = slot - 6
                        vec = [0.0, 0.0, 0.0, 0.0]
                        vec[ax] = 1.0 / env["obj_scale"][ax]
                        return _to_u32_vec(vec)
                    if slot in (4, 14):
                        return _to_u32_vec([1.0 / env["obj_scale"][i] for i in range(3)] + [1.0 if slot == 4 else 0.0])
                return _to_u32_vec([1.0, 1.0, 1.0, 1.0])
            if base.startswith("cb3[") and self.mat_cb != "cb3":
                slot = _eval_cb_slot(base[4:-1])
                if slot == 114:
                    return [0, 0, 0, 0]
                if slot in (4, 5, 11) and "Niagara" in str(self.mat.get("PsVertexFactory", "")):
                    return _to_u32_vec([RawU32(0xFFFFFFFF)] * 4)
                if self.view_cb == "cb2":
                    # UE 4.20-4.21 (5.30-7.30) VS: View=cb2, Primitive=cb3 (LocalToWorld=0..3, InvScale=4 or 14)
                    if slot in (0, 1, 2):
                        vec = [0.0, 0.0, 0.0, 0.0]
                        vec[slot] = env["obj_scale"][slot]
                        return _to_u32_vec(vec)
                    if slot == 3:
                        return _to_u32_vec(env["obj_pos"] + [1.0])
                    if slot in (6, 7, 8):
                        ax = slot - 6
                        vec = [0.0, 0.0, 0.0, 0.0]
                        vec[ax] = 1.0 / env["obj_scale"][ax]
                        return _to_u32_vec(vec)
                    if slot in (4, 14):
                        return _to_u32_vec([1.0 / env["obj_scale"][i] for i in range(3)] + [1.0 if slot == 4 else 0.0])
                return _to_u32_vec([0.25, 0.25, 0.25, 0.25] if slot == 24 else [1.0, 1.0, 1.0, 1.0])
            if base.startswith("cb4[") and self.mat_cb != "cb4":
                slot = _eval_cb_slot(base[4:-1])
                return _to_u32_vec([0.25, 0.25, 0.25, 0.25] if slot == 24 else [1.0, 1.0, 1.0, 1.0])
            if base.startswith("cb0[") and self.mat_cb != "cb0" and self.view_cb != "cb0" and "MD_LightFunction" in str(self.mat.get("MaterialDomain", "")):
                slot = _eval_cb_slot(base[4:-1])
                if slot == 1: return _to_u32_vec([1.0, 1.0, 0.0, 0.0])
                if slot == 6: return _to_u32_vec([1.0, 0.0, 0.0, 0.0])
                if slot == 7: return _to_u32_vec([0.0, 1.0, 0.0, 0.0])
                if slot == 8: return _to_u32_vec([0.0, 0.0, 1.0, 0.0])
                if slot == 9: return _to_u32_vec([0.0, 0.0, 0.0, 1.0])
                if slot == 10: return _to_u32_vec([1e6, 0.0, 1.0, 0.0])
                return _to_u32_vec([0.0, 0.0, 0.0, 0.0])
            if base.startswith("cb0[") and self.mat_cb != "cb0" and self.view_cb != "cb0" and "MD_PostProcess" in str(self.mat.get("MaterialDomain", "")):
                slot = _eval_cb_slot(base[4:-1])
                if slot == 4:
                    return _to_u32_vec([0.0, 0.0, 0.0, 0.0])
                if slot == 5:
                    return _to_u32_vec([1.0, 1.0, 1.0, 1.0])
                if slot == 6:
                    return _to_u32_vec([0.0, 0.0, 1.0, 1.0])
                if slot == 37:
                    return _to_u32_vec([RawU32(0), RawU32(0), RawU32(1920), RawU32(1080)])
                if slot == 38:
                    return _to_u32_vec([1920.0, 1080.0, 1.0 / 1920.0, 1.0 / 1080.0])
            if base.startswith("cb0[") and self.mat_cb != "cb0" and self.view_cb != "cb0" and "MD_UI" in str(self.mat.get("MaterialDomain", "")):
                slot = _eval_cb_slot(base[4:-1])
                if slot in (3, 4, 5):
                    return _to_u32_vec([0.0, 0.0, 0.0, 0.0])
                return _to_u32_vec([1.0, 1.0, 1.0, 1.0])
            if base.startswith("cb0[") and self.mat_cb != "cb0" and self.view_cb != "cb0" and "MD_DeferredDecal" in str(self.mat.get("MaterialDomain", "")):
                slot = _eval_cb_slot(base[4:-1])
                if slot == 0: return _to_u32_vec([0.0, 0.0, 2.0 / 1920.0, 0.0])
                if slot == 1: return _to_u32_vec([0.0, 2.0 / 1080.0, 0.0, 0.0])
                if slot == 2: return _to_u32_vec([0.0, 0.0, 0.0, 0.0])
                if slot == 3: return _to_u32_vec([0.0, -1.0, -1.0, 1.0])
                if slot == 4: return _to_u32_vec([1.0, 0.0, 0.0, 0.0])
                if slot == 5: return _to_u32_vec([0.0, 1.0, 0.0, 0.0])
                if slot == 6: return _to_u32_vec([0.0, 0.0, 1.0, 0.0])
                if slot == 12: return _to_u32_vec([0.0, 0.0, 1.0, 0.0])
                if slot == 13: return _to_u32_vec([1.0, 1.0, 0.0, 0.0])  # UE4 DecalParams: FadeAlpha, LifetimeOpacity
                if slot == 14: return _to_u32_vec([1.0, 1.0, 0.0, 0.0])  # UE5 DecalParams: FadeAlpha, LifetimeOpacity
                return _to_u32_vec([0.0, 0.0, 0.0, 0.0])
            if base.startswith("icb[") and self.icb_rows:
                slot = _eval_cb_slot(base[4:-1])
                slot = min(max(0, slot), len(self.icb_rows) - 1)
                return list(self.icb_rows[slot])
            if base in regs_u:
                return list(regs_u[base])
            if base.startswith("cb") and "[" in base:
                return _to_u32_vec([1.0, 1.0, 1.0, 1.0])
            return [0, 0, 0, 0]

        def parse_lit_u32(raw: str) -> List[int]:
            vals = []
            for tok in raw[2:-1].split(","):
                t = tok.strip()
                if not t:
                    continue
                if t.startswith("0x") or t.startswith("0X"):
                    vals.append(int(t, 16) & 0xFFFFFFFF)
                elif "#INF" in t.upper() or "#QNAN" in t.upper() or "#SNAN" in t.upper() or "#IND" in t.upper():
                    tu = t.upper()
                    if "NAN" in tu or "IND" in tu:
                        vals.append(_f2u(float("nan")))
                    elif tu.startswith("-"):
                        vals.append(_f2u(float("-inf")))
                    else:
                        vals.append(_f2u(float("inf")))
                elif "." in t or "e" in t.lower():
                    vals.append(_f2u(float(t)))
                else:
                    vals.append(int(t) & 0xFFFFFFFF)
            while len(vals) < 4:
                vals.append(vals[-1] if vals else 0)
            return vals[:4]

        def get_op_u(raw: str, int_neg: bool = False) -> List[int]:
            raw = raw.strip()
            neg = False
            abs_v = False
            if raw.startswith("-"):
                neg = True
                raw = raw[1:]
            if raw.startswith("|") and raw.endswith("|"):
                abs_v = True
                raw = raw[1:-1]
            if raw.startswith("l(") and raw.endswith(")"):
                vals = parse_lit_u32(raw)
            else:
                base, swiz = split_reg_swizzle(raw)
                vec = resolve_base_u32(base)
                if not swiz:
                    vals = vec[:4]
                else:
                    vals = [vec[SWIZ_MAP[c]] for c in swiz]
                    while len(vals) < 4:
                        vals.append(vals[-1])
            if abs_v:
                vals = [x & 0x7FFFFFFF for x in vals]
            if neg:
                if int_neg:
                    vals = [(-x) & 0xFFFFFFFF for x in vals]
                else:
                    vals = [x ^ 0x80000000 for x in vals]
            return vals[:4]

        def get_op_f(raw: str) -> List[float]:
            raw = raw.strip()
            neg = False
            abs_v = False
            if raw.startswith("-"):
                neg = True
                raw = raw[1:]
            if raw.startswith("|") and raw.endswith("|"):
                abs_v = True
                raw = raw[1:-1]
            if raw.startswith("l(") and raw.endswith(")"):
                uvals = parse_lit_u32(raw)
            else:
                base, swiz = split_reg_swizzle(raw)
                vec = resolve_base_u32(base)
                if not swiz:
                    uvals = vec[:4]
                else:
                    uvals = [vec[SWIZ_MAP[c]] for c in swiz]
                    while len(uvals) < 4:
                        uvals.append(uvals[-1])
            vals = [_u2f(u) for u in uvals]
            if abs_v:
                vals = [abs(x) for x in vals]
            if neg:
                vals = [-x for x in vals]
            return vals[:4]

        def set_op_u(dst: str, uvals: List[int]):
            base, mask = split_reg_swizzle(dst)
            if base == "null":
                return
            cur = list(regs_u.get(base, [0, 0, 0, 0]))
            u4 = [(u & 0xFFFFFFFF) for u in uvals[:4]]
            while len(u4) < 4:
                u4.append(u4[-1] if u4 else 0)
            if not mask:
                regs_u[base] = u4
            else:
                for ch in mask:
                    lane = SWIZ_MAP[ch]
                    cur[lane] = u4[lane]
                regs_u[base] = cur

        def set_op_f(dst: str, vals: List[float], sat: bool = False):
            if sat:
                vals = [min(1.0, max(0.0, x)) for x in vals]
            set_op_u(dst, [_f2u(x) for x in vals])

        ip = 0
        steps = 0
        n_inst = len(self.insts)
        while ip < n_inst and steps < 100000:
            steps += 1
            op, sat, args, raw = self.insts[ip]
            if op == "if_nz":
                cond = get_op_u(args[0])[0] != 0
                if cond:
                    ip += 1
                elif ip in self.else_of:
                    ip = self.else_of[ip] + 1
                else:
                    ip = self.endif_of.get(ip, ip) + 1
                continue
            elif op == "if_z":
                cond = get_op_u(args[0])[0] == 0
                if cond:
                    ip += 1
                elif ip in self.else_of:
                    ip = self.else_of[ip] + 1
                else:
                    ip = self.endif_of.get(ip, ip) + 1
                continue
            elif op == "else":
                ip = self.endif_of.get(ip, ip) + 1
                continue
            elif op == "endif":
                ip += 1
                continue
            elif op == "ret":
                break
            elif op == "discard_nz":
                if (get_op_u(args[0])[0] & 0x7FFFFFFF) != 0:
                    discarded = True
            elif op == "discard_z":
                if (get_op_u(args[0])[0] & 0x7FFFFFFF) == 0:
                    discarded = True
            elif op == "switch":
                ip = self.endswitch_of.get(ip, ip) + 1
                continue
            elif op == "loop":
                ip += 1
                continue
            elif op == "endloop":
                ip += 1
                continue
            elif op == "mov":
                if sat:
                    set_op_f(args[0], get_op_f(args[1]), True)
                else:
                    set_op_u(args[0], get_op_u(args[1]))
            elif op == "movc":
                cu = get_op_u(args[1])
                au = get_op_u(args[2])
                bu = get_op_u(args[3])
                res_u = [au[i] if (cu[i] & 0x7FFFFFFF) != 0 else bu[i] for i in range(4)]
                if sat:
                    set_op_f(args[0], [_u2f(u) for u in res_u], True)
                else:
                    set_op_u(args[0], res_u)
            elif op == "swapc":
                cu = get_op_u(args[2])
                s1u = get_op_u(args[3])
                s2u = get_op_u(args[4])
                d0 = [s2u[i] if (cu[i] & 0x7FFFFFFF) != 0 else s1u[i] for i in range(4)]
                d1 = [s1u[i] if (cu[i] & 0x7FFFFFFF) != 0 else s2u[i] for i in range(4)]
                set_op_u(args[0], d0)
                set_op_u(args[1], d1)
            elif op == "add":
                a, b = get_op_f(args[1]), get_op_f(args[2])
                set_op_f(args[0], [a[i] + b[i] for i in range(4)], sat)
            elif op == "mul":
                a, b = get_op_f(args[1]), get_op_f(args[2])
                set_op_f(args[0], [a[i] * b[i] for i in range(4)], sat)
            elif op == "mad":
                a, b, c = get_op_f(args[1]), get_op_f(args[2]), get_op_f(args[3])
                set_op_f(args[0], [a[i] * b[i] + c[i] for i in range(4)], sat)
            elif op == "div":
                a, b = get_op_f(args[1]), get_op_f(args[2])
                set_op_f(args[0], [a[i] / b[i] if abs(b[i]) > 1e-12 else 0.0 for i in range(4)], sat)
            elif op == "rcp":
                a = get_op_f(args[1])
                set_op_f(args[0], [1.0 / x if abs(x) > 1e-12 else 0.0 for x in a], sat)
            elif op == "min":
                a, b = get_op_f(args[1]), get_op_f(args[2])
                set_op_f(args[0], [min(a[i], b[i]) for i in range(4)], sat)
            elif op == "max":
                a, b = get_op_f(args[1]), get_op_f(args[2])
                set_op_f(args[0], [max(a[i], b[i]) for i in range(4)], sat)
            elif op == "dp2":
                a, b = get_op_f(args[1]), get_op_f(args[2])
                d = a[0] * b[0] + a[1] * b[1]
                set_op_f(args[0], [d, d, d, d], sat)
            elif op == "dp3":
                a, b = get_op_f(args[1]), get_op_f(args[2])
                d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
                set_op_f(args[0], [d, d, d, d], sat)
            elif op == "dp4":
                a, b = get_op_f(args[1]), get_op_f(args[2])
                d = sum(a[i] * b[i] for i in range(4))
                set_op_f(args[0], [d, d, d, d], sat)
            elif op == "sqrt":
                a = get_op_f(args[1])
                set_op_f(args[0], [math.sqrt(max(0.0, x)) for x in a], sat)
            elif op == "rsq":
                a = get_op_f(args[1])
                set_op_f(args[0], [1.0 / math.sqrt(max(1e-12, x)) for x in a], sat)
            elif op == "frc":
                a = get_op_f(args[1])
                set_op_f(args[0], [x - math.floor(x) for x in a], sat)
            elif op == "round_pi":
                a = get_op_f(args[1])
                set_op_f(args[0], [float(math.ceil(x)) for x in a], sat)
            elif op == "round_ni":
                a = get_op_f(args[1])
                set_op_f(args[0], [float(math.floor(x)) for x in a], sat)
            elif op == "round_ne":
                a = get_op_f(args[1])
                set_op_f(args[0], [float(round(x)) for x in a], sat)
            elif op == "round_z":
                a = get_op_f(args[1])
                set_op_f(args[0], [float(int(x)) for x in a], sat)
            elif op == "log":
                a = get_op_f(args[1])
                set_op_f(args[0], [math.log2(max(1e-12, x)) for x in a], sat)
            elif op == "exp":
                a = get_op_f(args[1])
                set_op_f(args[0], [math.pow(2.0, min(80.0, max(-80.0, x))) for x in a], sat)
            elif op == "sincos":
                a = get_op_f(args[2])
                if args[0] != "null":
                    set_op_f(args[0], [math.sin(x) for x in a], sat)
                if args[1] != "null":
                    set_op_f(args[1], [math.cos(x) for x in a], sat)
            elif op.startswith("deriv_rtx"):
                set_op_f(args[0], [0.0005, 0.0, 0.0, 0.0], sat)
            elif op.startswith("deriv_rty"):
                set_op_f(args[0], [0.0, 0.0005, 0.0, 0.0], sat)
            elif op == "ge":
                a, b = get_op_f(args[1]), get_op_f(args[2])
                set_op_u(args[0], [0xFFFFFFFF if a[i] >= b[i] else 0 for i in range(4)])
            elif op == "lt":
                a, b = get_op_f(args[1]), get_op_f(args[2])
                set_op_u(args[0], [0xFFFFFFFF if a[i] < b[i] else 0 for i in range(4)])
            elif op == "eq":
                a, b = get_op_f(args[1]), get_op_f(args[2])
                set_op_u(args[0], [0xFFFFFFFF if a[i] == b[i] else 0 for i in range(4)])
            elif op == "ne":
                a, b = get_op_f(args[1]), get_op_f(args[2])
                set_op_u(args[0], [0xFFFFFFFF if a[i] != b[i] else 0 for i in range(4)])
            elif op == "ieq":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [0xFFFFFFFF if a[i] == b[i] else 0 for i in range(4)])
            elif op == "ine":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [0xFFFFFFFF if a[i] != b[i] else 0 for i in range(4)])
            elif op == "ige":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [0xFFFFFFFF if _u2i(a[i]) >= _u2i(b[i]) else 0 for i in range(4)])
            elif op == "ilt":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [0xFFFFFFFF if _u2i(a[i]) < _u2i(b[i]) else 0 for i in range(4)])
            elif op == "uge":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [0xFFFFFFFF if a[i] >= b[i] else 0 for i in range(4)])
            elif op == "ult":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [0xFFFFFFFF if a[i] < b[i] else 0 for i in range(4)])
            elif op == "ftoi":
                a = get_op_f(args[1])
                set_op_u(args[0], [int(x) & 0xFFFFFFFF for x in a])
            elif op == "ftou":
                a = get_op_f(args[1])
                set_op_u(args[0], [max(0, int(x)) & 0xFFFFFFFF for x in a])
            elif op == "itof":
                a = get_op_u(args[1], int_neg=True)
                set_op_f(args[0], [float(_u2i(x)) for x in a], sat)
            elif op == "utof":
                a = get_op_u(args[1], int_neg=True)
                set_op_f(args[0], [float(x) for x in a], sat)
            elif op == "iadd":
                a, b = get_op_u(args[1], int_neg=True), get_op_u(args[2], int_neg=True)
                set_op_u(args[0], [(a[i] + b[i]) & 0xFFFFFFFF for i in range(4)])
            elif op == "ineg":
                a = get_op_u(args[1], int_neg=True)
                set_op_u(args[0], [(-a[i]) & 0xFFFFFFFF for i in range(4)])
            elif op == "imax":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [a[i] if _u2i(a[i]) >= _u2i(b[i]) else b[i] for i in range(4)])
            elif op == "imin":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [a[i] if _u2i(a[i]) <= _u2i(b[i]) else b[i] for i in range(4)])
            elif op == "umax":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [max(a[i], b[i]) for i in range(4)])
            elif op == "umin":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [min(a[i], b[i]) for i in range(4)])
            elif op == "ishl":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [(a[i] << (b[i] & 0x1F)) & 0xFFFFFFFF for i in range(4)])
            elif op == "ushr":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [a[i] >> (b[i] & 0x1F) for i in range(4)])
            elif op == "ishr":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [(_u2i(a[i]) >> (b[i] & 0x1F)) & 0xFFFFFFFF for i in range(4)])
            elif op == "ubfe":
                w, off, src = get_op_u(args[1]), get_op_u(args[2]), get_op_u(args[3])
                out = []
                for i in range(4):
                    wi = w[i] & 0x1F
                    oi = off[i] & 0x1F
                    out.append(0 if wi == 0 else ((src[i] >> oi) & ((1 << wi) - 1)))
                set_op_u(args[0], out)
            elif op == "ibfe":
                w, off, src = get_op_u(args[1]), get_op_u(args[2]), get_op_u(args[3])
                out = []
                for i in range(4):
                    wi = w[i] & 0x1F
                    oi = off[i] & 0x1F
                    if wi == 0:
                        out.append(0)
                    else:
                        v = (src[i] >> oi) & ((1 << wi) - 1)
                        if v & (1 << (wi - 1)):
                            v |= (~((1 << wi) - 1)) & 0xFFFFFFFF
                        out.append(v)
                set_op_u(args[0], out)
            elif op == "bfi":
                w, off, s2, s3 = get_op_u(args[1]), get_op_u(args[2]), get_op_u(args[3]), get_op_u(args[4])
                out = []
                for i in range(4):
                    wi = w[i] & 0x1F
                    oi = off[i] & 0x1F
                    if wi == 0:
                        out.append(s3[i])
                    else:
                        bm = (((1 << wi) - 1) << oi) & 0xFFFFFFFF
                        out.append((((s2[i] << oi) & bm) | (s3[i] & (~bm & 0xFFFFFFFF))) & 0xFFFFFFFF)
                set_op_u(args[0], out)
            elif op == "and":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [a[i] & b[i] for i in range(4)])
            elif op == "or":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [a[i] | b[i] for i in range(4)])
            elif op == "xor":
                a, b = get_op_u(args[1]), get_op_u(args[2])
                set_op_u(args[0], [a[i] ^ b[i] for i in range(4)])
            elif op == "not":
                a = get_op_u(args[1])
                set_op_u(args[0], [(~a[i]) & 0xFFFFFFFF for i in range(4)])
            elif op == "udiv":
                a, b = get_op_u(args[2]), get_op_u(args[3])
                q = [(a[i] // b[i]) if b[i] else 0xFFFFFFFF for i in range(4)]
                r = [(a[i] % b[i]) if b[i] else a[i] for i in range(4)]
                if args[0] != "null":
                    set_op_u(args[0], q)
                if args[1] != "null":
                    set_op_u(args[1], r)
            elif op == "imul":
                a, b = get_op_u(args[2], int_neg=True), get_op_u(args[3], int_neg=True)
                lo = [((_u2i(a[i]) * _u2i(b[i])) & 0xFFFFFFFF) for i in range(4)]
                hi = [(((_u2i(a[i]) * _u2i(b[i])) >> 32) & 0xFFFFFFFF) for i in range(4)]
                if args[0] != "null":
                    set_op_u(args[0], hi)
                if args[1] != "null":
                    set_op_u(args[1], lo)
                    base_r, mask_r = split_reg_swizzle(args[1])
                    for lc in (mask_r or "xyzw"):
                        prim_offsets[f"{base_r}.{lc}"] = lo[SWIZ_MAP[lc]] % self.prim_stride
            elif op == "imad":
                a, b, c = get_op_u(args[1], int_neg=True), get_op_u(args[2], int_neg=True), get_op_u(args[3], int_neg=True)
                res_u = [((_u2i(a[i]) * _u2i(b[i]) + _u2i(c[i])) & 0xFFFFFFFF) for i in range(4)]
                set_op_u(args[0], res_u)
                base_r, mask_r = split_reg_swizzle(args[0])
                for lc in (mask_r or "xyzw"):
                    prim_offsets[f"{base_r}.{lc}"] = res_u[SWIZ_MAP[lc]] % self.prim_stride
            elif op == "ld_structured_indexable":
                off_val = prim_offsets.get(args[1], get_op_u(args[1])[0] % self.prim_stride)
                byte_off = 0
                if len(args) >= 3 and args[2].startswith("l(") and args[2].endswith(")"):
                    byte_off = int(float(args[2][2:-1])) // 4
                base_r, mask_r = split_reg_swizzle(args[0])
                for lc in (mask_r or "xyzw"):
                    prim_offsets.pop(f"{base_r}.{lc}", None)
                sb_base, t_swiz = split_reg_swizzle(args[3]) if len(args) >= 4 else ("", "")
                sb = (env.get("struct_buffers") or {}).get(sb_base)
                if sb is not None:
                    raw_idx = get_op_u(args[1])[0]
                    entry = sb.get(raw_idx, [0, 0, 0, 0])
                    uvec = _to_u32_vec(entry)
                    if byte_off > 0 and byte_off < 4:
                        uvec = uvec[byte_off:] + uvec[:byte_off]
                    if t_swiz:
                        uvec = [uvec[SWIZ_MAP[c]] for c in t_swiz]
                        while len(uvec) < 4:
                            uvec.append(uvec[-1])
                    set_op_u(args[0], uvec)
                    ip += 1
                    continue
                if "(uint" in raw or (self.prim_stride in (37, 41, 44) and off_val in (0, 27)):
                    uvec = [0, 0, 0, 0]
                    if byte_off > 0 and byte_off < 4:
                        uvec = uvec[byte_off:] + uvec[:byte_off]
                    if t_swiz:
                        uvec = [uvec[SWIZ_MAP[c]] for c in t_swiz]
                        while len(uvec) < 4: uvec.append(uvec[-1])
                    set_op_u(args[0], uvec)
                else:
                    if self.prim_stride in (41, 44):
                        # UE5 GPUScene FPrimitiveSceneData (SceneData.ush, stride=41/44)
                        if off_val in (2, 3, 4):
                            ax = off_val - 2
                            vec = [0.0, 0.0, 0.0, env["obj_pos"][ax]]
                            vec[ax] = env["obj_scale"][ax]
                        elif off_val in (5, 6, 7):
                            ax = off_val - 5
                            vec = [0.0, 0.0, 0.0, -env["obj_pos"][ax] / env["obj_scale"][ax]]
                            vec[ax] = 1.0 / env["obj_scale"][ax]
                        elif off_val == 17:
                            vec = [1.0 / env["obj_scale"][i] for i in range(3)] + [100.0]
                        elif off_val == 18:
                            vec = [0.0, 0.0, 0.0, 100.0]
                        elif off_val in (19, 21):
                            vec = env["obj_pos"] + [0.0]
                        elif off_val == 22:
                            vec = [0.0, 1.0, 0.0, 0.0]
                        elif off_val == 23:
                            vec = env["obj_scale"] + [1.0]
                        elif off_val in (24, 26):
                            vec = [-100.0, -100.0, -100.0, 0.0]
                        elif off_val in (25, 27):
                            vec = [100.0, 100.0, 100.0, 0.0]
                        else:
                            vec = [0.0, 0.0, 0.0, 0.0]
                    elif self.prim_stride == 37:
                        # UE 5.0 GPUScene FPrimitiveSceneData (stride=37): row 1 = PositionHigh, row 19 = PositionLow
                        if off_val == 1:
                            vec = [0.0, 0.0, 0.0, 0.0]
                        elif off_val == 18:
                            vec = [0.0, 0.0, 0.0, 100.0]
                        elif off_val == 19:
                            # UE 5.0 GPUScene FPrimitiveSceneData (stride=37): ObjectBounds = (PositionLow.xyz, ObjectRadius)
                            vec = env["obj_pos"] + [100.0]
                        elif off_val == 25:
                            vec = [-100.0, -100.0, -100.0, 0.0]
                        elif off_val == 26:
                            vec = [100.0, 100.0, 100.0, 0.0]
                        else:
                            vec = [0.0, 0.0, 0.0, 0.0]
                    else:
                        if off_val in (3, 18):
                            vec = env["obj_pos"] + [1.0]
                        elif off_val == 5:
                            vec = env["obj_pos"] + [100.0]
                        elif off_val in (23, 25):
                            vec = [-100.0, -100.0, -100.0, 0.0]
                        elif off_val in (24, 26):
                            vec = [100.0, 100.0, 100.0, 0.0]
                        elif off_val == 4:
                            vec = [1.0 / env["obj_scale"][0], 1.0 / env["obj_scale"][1], 1.0 / env["obj_scale"][2], 1.0]
                        elif off_val in (0, 1, 2):
                            vec = [0.0, 0.0, 0.0, 0.0]
                            vec[off_val] = env["obj_scale"][off_val]
                        elif off_val in (6, 7, 8):
                            ax = off_val - 6
                            vec = [0.0, 0.0, 0.0, 0.0]
                            vec[ax] = 1.0 / env["obj_scale"][ax]
                        elif off_val == 9:
                            vec = [-env["obj_pos"][i] / env["obj_scale"][i] for i in range(3)] + [1.0]
                        elif off_val in (20, 21):
                            # UE4 primitive orientation (36-row layout); match UE5 row 22.
                            vec = [0.0, 1.0, 0.0, 0.0]
                        else:
                            vec = [0.0, 0.0, 0.0, 0.0]
                    if byte_off > 0 and byte_off < 4:
                        vec = vec[byte_off:] + vec[:byte_off]
                    if t_swiz:
                        vec = [vec[SWIZ_MAP[c]] for c in t_swiz]
                        while len(vec) < 4:
                            vec.append(vec[-1])
                    set_op_f(args[0], vec)
            elif op == "ld_indexable":
                t_base, t_swiz = split_reg_swizzle(args[2]) if len(args) >= 3 else ("t1", "")
                t_num = int(t_base[1:]) if t_base.startswith("t") and t_base[1:].isdigit() else 1
                tb_map = env.get("typed_buffers") or {}
                if t_base in tb_map:
                    raw_idx = get_op_u(args[1])[0]
                    t_spec = tb_map[t_base]
                    vec = list(t_spec(raw_idx, args[0], t_swiz) if callable(t_spec) else t_spec.get(raw_idx, [0.0, 0.0, 0.0, 0.0]))
                    if "(uint" in raw:
                        uvec = _to_u32_vec(vec)
                        if t_swiz:
                            uvec = [uvec[SWIZ_MAP[c]] for c in t_swiz]
                            while len(uvec) < 4: uvec.append(uvec[-1])
                        set_op_u(args[0], uvec)
                    else:
                        if t_swiz:
                            vec = [vec[SWIZ_MAP[c]] for c in t_swiz]
                            while len(vec) < 4: vec.append(vec[-1])
                        set_op_f(args[0], vec)
                    ip += 1
                    continue
                if "(uint" in raw:
                    set_op_u(args[0], [0, 0, 0, 0])
                elif "(texture2d)" in raw:
                    # View.SSProfilesTexture or similar LUT read (neutral roughness modulator = 0.5)
                    vec = [0.5, 0.5, 0.5, 0.5]
                    if t_swiz:
                        vec = [vec[SWIZ_MAP[c]] for c in t_swiz]
                        while len(vec) < 4:
                            vec.append(vec[-1])
                    set_op_f(args[0], vec)
                else:
                    tag = ld_kind.get(ip)
                    is_col = (tag and tag[0] == "col") or (col_slot is not None and t_num == col_slot) or (col_slot is None and tag is None and t_num > tb_slot)
                    if tag and tag[0] == "tx":
                        vec = [1.0, 0.0, 0.0, 0.0]
                    elif tag and tag[0] == "tz":
                        vec = [0.0, 0.0, 1.0, 1.0]
                    elif is_col:
                        vc = env["vcol"]
                        vec = [vc[2], vc[1], vc[0], vc[3]]
                    elif tag and tag[0] == "uv":
                        if tag[1] >= 1:
                            vec = [env["uv2"][0], env["uv2"][1], env["uv2"][0], env["uv2"][1]]
                        else:
                            vec = [env["uv0"][0], env["uv0"][1], env["uv0"][0], env["uv0"][1]]
                    elif t_num == tb_slot:
                        vec = [1.0, 0.0, 0.0, 0.0] if t_swiz == "wxyz" else [0.0, 0.0, 1.0, 1.0]
                    else:
                        _, dst_m = split_reg_swizzle(args[0])
                        if "z" in dst_m or "w" in dst_m or t_swiz.startswith("zw"):
                            vec = [env["uv2"][0], env["uv2"][1], env["uv2"][0], env["uv2"][1]]
                        else:
                            vec = [env["uv0"][0], env["uv0"][1], env["uv0"][0], env["uv0"][1]]
                    if t_swiz:
                        vec = [vec[SWIZ_MAP[c]] for c in t_swiz]
                        while len(vec) < 4:
                            vec.append(vec[-1])
                    set_op_f(args[0], vec)
            elif op.startswith("sample"):
                if "(texture3d)" in raw or "(texturecube)" in raw:
                    _, t_swiz = split_reg_swizzle(args[2])
                    vec3d = [0.0, 0.0, 0.0, 1.0]
                    if t_swiz:
                        vec3d = [vec3d[SWIZ_MAP[c]] for c in t_swiz]
                        while len(vec3d) < 4:
                            vec3d.append(vec3d[-1])
                    set_op_f(args[0], vec3d, sat)
                    ip += 1
                    continue
                uv = get_op_f(args[1])
                t_base, t_swiz = split_reg_swizzle(args[2])
                tex_val = env["sample_fn"](t_base, uv[0], uv[1], self.is_vs)
                if t_swiz:
                    swizzled = [tex_val[SWIZ_MAP[c]] for c in t_swiz]
                    while len(swizzled) < 4:
                        swizzled.append(swizzled[-1])
                    tex_val = swizzled
                set_op_f(args[0], tex_val, sat)
            elif op == "store_uav_typed":
                pass
            ip += 1

        out_f = {k: [_u2f(u) for u in v] for k, v in regs_u.items()}
        out_f["_discarded"] = [1.0 if discarded else 0.0, 0.0, 0.0, 0.0]
        return out_f


def make_test_envs(mat: dict, input_sig: dict = None):
    envs = []
    for k in range(6):
        u = 0.17 + 0.13 * k
        v = 0.23 + 0.11 * k
        cam = [0.2 * (k - 2), -0.4, 0.85]
        clen = math.sqrt(sum(c * c for c in cam))
        cam = [c / clen for c in cam]
        wpos = [100.0 + 30.0 * k, -50.0 + 20.0 * k, 10.0 * k]
        opos = [120.0, -30.0, 15.0]
        oscale = [2.5, 2.5, 2.5]
        vcol = [0.15 * k if k < 4 else 0.0, 0.15 + 0.12 * k, 0.8 - 0.1 * k, 1.0]
        time_val = 1.37 + 0.4 * k

        ps_tex_slots_map = mat.get("PsTextureSlots", {}) if mat else {}
        vs_tex_slots_map = mat.get("VsTextureSlots", {}) if mat else {}
        textures_meta = mat.get("Textures", {}) if mat else {}

        def _is_normal_tex(t_key: str) -> bool:
            meta = textures_meta.get(t_key)
            if isinstance(meta, dict):
                cs = str(meta.get("CompressionSettings", ""))
                if "Normalmap" in cs:
                    return True
                return False
            low = t_key.lower()
            return low.endswith("_n") or low.endswith("_normal") or "_n." in low

        def sample_fn(t_base, su, sv, is_vs=False, slots_override=None, kk=k):
            if slots_override is not None:
                slots_map = slots_override
            else:
                slots_map = vs_tex_slots_map if (is_vs and vs_tex_slots_map) else ps_tex_slots_map
            t_key = slots_map.get(t_base, t_base)
            t_id = sum((idx + 1) * ord(ch) for idx, ch in enumerate(t_key)) * 0.37
            if _is_normal_tex(t_key):
                nx = 0.35 * math.sin(su * 5.3 + t_id * 0.1)
                ny = 0.35 * math.cos(sv * 4.7 + kk * 0.2)
                nz = math.sqrt(max(0.0, 1.0 - nx * nx - ny * ny))
                return [nx * 0.5 + 0.5, ny * 0.5 + 0.5, nz * 0.5 + 0.5, 0.8]
            r = 0.15 + 0.7 * ((math.sin(su * 12.3 + kk + t_id * 0.1) * 0.5 + 0.5))
            g = 0.15 + 0.7 * ((math.cos(sv * 9.7 + kk + t_id * 0.2) * 0.5 + 0.5))
            b = 0.15 + 0.7 * ((math.sin((su + sv) * 7.1 + t_id + kk * 1.3) * 0.5 + 0.5))
            a = 0.8
            return [r, g, b, a]

        is_decal_dom = "MD_DeferredDecal" in str(mat.get("MaterialDomain", "")) if mat else False
        if is_decal_dom:
            wpos = [u, v, 0.0]
            twpos = [u, v, 0.0]
            pre_view = [0.0, 0.0, 0.0]
        else:
            twpos = [-cam[0] * 200.0, -cam[1] * 200.0, -cam[2] * 200.0]
            pre_view = [twpos[i] - wpos[i] for i in range(3)]

        inputs = {}
        vf = str(mat.get("PsVertexFactory", "")) if mat else ""
        dom = str(mat.get("MaterialDomain", "")) if mat else ""
        is_ui_dom = "MD_UI" in dom
        is_niagara_sprite = "NiagaraSprite" in vf
        is_niagara_mesh = "NiagaraMesh" in vf
        is_niagara_ribbon = "NiagaraRibbon" in vf
        is_cascade_beam = "ParticleBeam" in vf
        is_cascade_particle = ("ParticleSprite" in vf) or ("GPUSprite" in vf) or ("MeshParticle" in vf)
        if input_sig:
            has_tc0 = any(sem == "TEXCOORD" and idx == 0 for sem, idx in input_sig.values())
            has_col1 = any(sem == "COLOR" and idx == 1 for sem, idx in input_sig.values())
            for reg, (sem, idx) in input_sig.items():
                if sem == "TEXCOORD" and idx == 10:
                    inputs[reg] = [1.0, 0.0, 0.0, 0.0]
                elif sem == "TEXCOORD" and idx == 11:
                    inputs[reg] = [0.0, 0.0, 1.0, 1.0]
                elif sem == "TANGENTX":
                    inputs[reg] = [1.0, 0.0, 0.0, 0.0]
                elif sem == "TANGENTZ":
                    inputs[reg] = [0.0, 0.0, 1.0, 1.0]
                elif sem == "SV_IsFrontFace":
                    inputs[reg] = [1.0, 1.0, 1.0, 1.0]
                elif sem == "COLOR" and idx >= 1:
                    inputs[reg] = [1.0, 1.0, 1.0, 1.0]
                elif sem == "COLOR":
                    inputs[reg] = [1.0, 1.0, 1.0, 1.0] if is_ui_dom else vcol
                elif sem == "TEXCOORD" and idx == 0:
                    if is_niagara_sprite or "ParticleSprite" in vf:
                        inputs[reg] = [1.0, 1.0, 1.0, 1.0]
                    else:
                        inputs[reg] = [u, v, u * 0.5, v * 0.5]
                elif sem == "TEXCOORD" and idx == 1:
                    if is_ui_dom:
                        inputs[reg] = [u, v, u * 0.5, v * 0.5]
                    elif is_niagara_sprite or "ParticleSprite" in vf or (is_niagara_mesh and not has_tc0):
                        inputs[reg] = [u, v, 0.0, 0.0]
                    else:
                        inputs[reg] = [u * 0.5, v * 0.5, u * 0.25, v * 0.25]
                elif sem == "TEXCOORD" and idx == 2:
                    if is_niagara_ribbon:
                        inputs[reg] = [1.0, 1.0, 1.0, 1.0]
                    elif is_cascade_beam:
                        inputs[reg] = [u, v, u * 0.5, v * 0.5]
                    elif is_ui_dom or (is_niagara_mesh and not has_tc0):
                        inputs[reg] = [u * 0.5, v * 0.5, u * 0.25, v * 0.25]
                    else:
                        inputs[reg] = [u * 0.25, v * 0.25, 0.0, 0.0]
                elif sem == "TEXCOORD" and idx == 3:
                    if is_niagara_ribbon:
                        inputs[reg] = [u, v, u * 0.5, v * 0.5]
                    elif is_cascade_beam:
                        inputs[reg] = [u * 0.5, v * 0.5, u * 0.25, v * 0.25]
                    else:
                        inputs[reg] = [u * 0.25, v * 0.25, u * 0.25, v * 0.25]
                elif sem == "TEXCOORD" and idx == 5 and is_cascade_particle and not has_col1:
                    inputs[reg] = [1.0, 1.0, 1.0, 1.0]
                elif sem == "TEXCOORD" and idx in (8, 9):
                    inputs[reg] = [twpos[0], twpos[1], twpos[2], 1.0]
                elif sem == "TEXCOORD" and idx == 7:
                    inputs[reg] = [0.0, 0.0, 0.0, 1.0]
                elif sem in ("PARTICLE_RANDOM", "PARTICLE_TIME"):
                    inputs[reg] = [0.5, 0.5, 0.5, 0.5]
                elif sem == "PARTICLE_SUBUVS":
                    inputs[reg] = [u, v, u * 0.5, v * 0.5]
                elif sem == "PARTICLE_DYNAMIC_PARAM":
                    inputs[reg] = [1.0, 1.0, 1.0, 1.0]
                elif sem == "TEXCOORD" and idx == 12:
                    inputs[reg] = [u, u, u, 0.0]
                elif sem == "TEXCOORD" and idx == 13:
                    inputs[reg] = [0.0, 0.0, 0.0, 0.0]
                elif sem == "TEXCOORD":
                    inputs[reg] = [u, v, 0.0, 0.0]
                elif sem.upper() == "SV_POSITION":
                    if 'MD_PostProcess' in str(mat.get('MaterialDomain', '')) or 'MD_LightFunction' in str(mat.get('MaterialDomain', '')) or is_decal_dom:
                        inputs[reg] = [math.floor(u * 1920) + 0.5, math.floor(v * 1080) + 0.5, 0.0, 1.0]
                    else:
                        inputs[reg] = [twpos[0], twpos[1], twpos[2], 1.0]
                else:
                    inputs[reg] = [0.0, 0.0, 0.0, 1.0]
        else:
            inputs = {
                "v0": [1.0, 0.0, 0.0, 0.0],
                "v1": [0.0, 0.0, 1.0, 0.0],
                "v2": vcol,
                "v3": [u, v, 0.0, 0.0],
                "v4": [0.0, 0.0, 0.0, 0.0],
                "v5": [0.0, 0.0, 0.0, 1.0],
                "v6": [twpos[0], twpos[1], twpos[2], 1.0],
            }

        envs.append({
            "inputs": inputs,
            "view_cb": {
                1: [1.0, 1.0, 1.0, 1.0] if is_ui_dom else [0.0, 1.0, 0.0, 0.0],
                3: [0.0, 0.0, 0.0, 0.0] if is_ui_dom else [0.0, 0.0, 0.0, 1.0],
                4: [1.0, 0.0, 0.0, 0.0],
                5: [0.0, 1.0, 0.0, 0.0],
                6: [0.0, 0.0, 0.0, 1.0],
                7: [pre_view[0], pre_view[1], 0.0, pre_view[2]],
                12: [1, 0, 0, 0],
                13: [0, 1, 0, 0],
                14: [0, 0, 1, 0],
                16: [1, 0, 0, 0],
                17: [0, 1, 0, 0],
                18: [0, 0, 1, 0],
                24: [1, 0, 0, 0],
                25: [0, 1, 0, 0],
                26: [0, 0, 1, 0],
                31: [0, 0, 1, 0],
                36: [1.0, 0.0, 0.0, 0.0],
                37: [0.0, 1.0, 0.0, 0.0],
                44: [1, 0, 0, 0],
                45: [0, 1, 0, 0],
                46: [0, 0, 1, 0],
                47: [0, 0, 0, 1],
                65: [0, 0, 0, -0.005],
                66: [0.5, -0.5, 0.5, 0.5],
                67: [-pre_view[0], -pre_view[1], -pre_view[2], 0.0],
                70: pre_view + [0.0],
                129: [0.0, 0.0, 0.0, 0.0],
                130: [1920.0, 1080.0, 1.0 / 1920.0, 1.0 / 1080.0],
                # BufferSizeAndInvSize: the fixture uses a full-buffer viewport.
                132: [1920.0, 1080.0, 1.0 / 1920.0, 1.0 / 1080.0],
                133: [0.0, 0.0, 1.0, 1.0],  # BufferBilinearUVMinMax
                135: [1.0, 1.0, 1.0, 1.0],
                136: [0.0, 0.0, 0.0, 1.0],
                137: [0.0, 0.0, 0.0, 1.0],
                138: [0.0, 0.0, 0.0, 1.0],
                139: [0.0, 1.0, 0.0, 0.0],
                140: [0.0, 0.0, 0.0, 0.0],
                141: [0.0, 0.0, 0.0, 1.0],
                142: [0.0, 0.0, time_val, time_val],
                143: [0.0, 0.0, 0.0, 0.0],
                144: [RawU32(1), RawU32(0), RawU32(1), RawU32(1)],
                145: [0.0, 0.0, 0.0, 0.0],
                152: [0.0, 0.0, 0.0, 0.0],
                154: [RawU32(0), RawU32(0), RawU32(0), RawU32(0)],
                155: [0.0, 0.0, 1.0, 0.0],  # View.AtmosphereLightDirection[0] (matches SkyAtmosphereLightDirection)
                161: [0.0, 0.0, 1.0, 0.0],  # Remapped View.AtmosphereLightDirection[0]
                183: [0.0, 0.0, 0.0, 0.0],
                185: [0.0, 0.0, 0.0, 0.0],
                229: [0.0, 0.0, 0.0, 1.0],
                230: [RawU32(1), RawU32(1), RawU32(1), RawU32(1)],
                232: [RawU32(0xFFFFFFFF), RawU32(0), RawU32(0), RawU32(0)],
                358: [65504.0, 65504.0, 65504.0, 65504.0],
            },
            "obj_pos": opos,
            "obj_scale": oscale,
            "sample_fn": sample_fn,
            "wpos": wpos,
            "cam": cam,
            "time": time_val,
            "vcol": vcol,
            "uv0": [u, v],
            "uv2": [u * 0.5, v * 0.5],
            "uv4": [u * 0.25, v * 0.25],
        })
    return envs


@dataclass
class Node:
    op: str
    args: tuple
    ch: int = 1
    is_sel: bool = False
    is_bp: bool = False


def eval_node(n: Node, env: dict, memo: dict) -> List[float]:
    nid = id(n)
    if nid in memo:
        return memo[nid]
    op, a = n.op, n.args
    if op == "const":
        res = list(a)
    elif op == "uv0":
        res = [env["uv0"][0], env["uv0"][1], 0.0, 0.0]
    elif op == "uv2":
        res = [env["uv2"][0], env["uv2"][1], 0.0, 0.0]
    elif op == "uv4":
        res = [env["uv4"][0], env["uv4"][1], 0.0, 0.0]
    elif op == "vcol":
        res = list(env["vcol"])
    elif op == "vnorm":
        res = [0.0, 0.0, 1.0, 1.0]
    elif op == "vtang":
        res = [1.0, 0.0, 0.0, 0.0]
    elif op == "cam":
        res = list(env["cam"]) + [0.0]
    elif op == "wpos":
        res = list(env["wpos"]) + [0.0]
    elif op == "opos":
        res = list(env["obj_pos"]) + [0.0]
    elif op == "oscale":
        res = list(env["obj_scale"]) + [0.0]
    elif op == "time":
        res = [env["time"]] * 4
    elif op == "tex":
        t_base, uv_n, pin = a
        uv = eval_node(uv_n, env, memo)
        t = env["sample_fn"](t_base, uv[0], uv[1])
        if pin == "RGB":
            res = [t[0], t[1], t[2], t[0]]
        elif pin == "R":
            res = [t[0]] * 4
        elif pin == "G":
            res = [t[1]] * 4
        elif pin == "B":
            res = [t[2]] * 4
        elif pin == "A":
            res = [t[3]] * 4
        else:
            res = t
    elif op == "mask":
        src, lanes = a
        sv = eval_node(src, env, memo)
        res = [sv[SWIZ_MAP[c]] for c in lanes]
        while len(res) < 4:
            res.append(res[-1])
    elif op == "combine":
        x, y = eval_node(a[0], env, memo), eval_node(a[1], env, memo)
        c1, c2 = a[0].ch, a[1].ch
        res = (x[:c1] + y[:c2] + [0.0]*4)[:4]
    elif op == "abs":
        sv = eval_node(a[0], env, memo)
        res = [abs(v) for v in sv]
    elif op == "neg":
        sv = eval_node(a[0], env, memo)
        res = [-v for v in sv]
    elif op == "sat":
        sv = eval_node(a[0], env, memo)
        res = [min(1.0, max(0.0, v)) for v in sv]
    elif op == "frc":
        sv = eval_node(a[0], env, memo)
        res = [v - math.floor(v) for v in sv]
    elif op == "ceil":
        sv = eval_node(a[0], env, memo)
        res = [float(math.ceil(v)) for v in sv]
    elif op == "floor":
        sv = eval_node(a[0], env, memo)
        res = [float(math.floor(v)) for v in sv]
    elif op == "round":
        sv = eval_node(a[0], env, memo)
        res = [float(round(v)) for v in sv]
    elif op == "sqrt":
        sv = eval_node(a[0], env, memo)
        res = [math.sqrt(max(0.0, v)) for v in sv]
    elif op == "sin":
        sv = eval_node(a[0], env, memo)
        res = [math.sin(v) for v in sv]
    elif op == "cos":
        sv = eval_node(a[0], env, memo)
        res = [math.cos(v) for v in sv]
    elif op == "log2":
        sv = eval_node(a[0], env, memo)
        res = [math.log2(max(1e-12, v)) for v in sv]
    elif op == "exp2":
        sv = eval_node(a[0], env, memo)
        res = [math.pow(2.0, min(80.0, max(-80.0, v))) for v in sv]
    elif op == "add":
        x, y = eval_node(a[0], env, memo), eval_node(a[1], env, memo)
        res = [x[i] + y[i] for i in range(4)]
    elif op == "mul":
        x, y = eval_node(a[0], env, memo), eval_node(a[1], env, memo)
        res = [x[i] * y[i] for i in range(4)]
    elif op == "div":
        x, y = eval_node(a[0], env, memo), eval_node(a[1], env, memo)
        res = [x[i] / y[i] if abs(y[i]) > 1e-12 else 0.0 for i in range(4)]
    elif op == "min":
        x, y = eval_node(a[0], env, memo), eval_node(a[1], env, memo)
        res = [min(x[i], y[i]) for i in range(4)]
    elif op == "max":
        x, y = eval_node(a[0], env, memo), eval_node(a[1], env, memo)
        res = [max(x[i], y[i]) for i in range(4)]
    elif op == "dp2":
        x, y = eval_node(a[0], env, memo), eval_node(a[1], env, memo)
        d = x[0]*y[0] + x[1]*y[1]
        res = [d]*4
    elif op == "dp3":
        x, y = eval_node(a[0], env, memo), eval_node(a[1], env, memo)
        d = x[0]*y[0] + x[1]*y[1] + x[2]*y[2]
        res = [d]*4
    elif op == "pow":
        x, y = eval_node(a[0], env, memo), eval_node(a[1], env, memo)
        res = [0.0 if x[i] <= 0.0 else math.pow(x[i], y[i]) for i in range(4)]
    elif op == "lerp":
        va, vb, val = eval_node(a[0], env, memo), eval_node(a[1], env, memo), eval_node(a[2], env, memo)
        res = [va[i] + (vb[i] - va[i]) * val[i] for i in range(4)]
    elif op == "if":
        cmp_op, ca, cb, vt, vf = a
        va, vb = eval_node(ca, env, memo)[0], eval_node(cb, env, memo)[0]
        vtrue, vfalse = eval_node(vt, env, memo), eval_node(vf, env, memo)
        cond = (va >= vb) if cmp_op == "ge" else (va < vb) if cmp_op == "lt" else (va == vb) if cmp_op == "eq" else (va != vb)
        res = vtrue if cond else vfalse
    else:
        res = [0.0, 0.0, 0.0, 0.0]
    memo[nid] = res
    return res


class TranslatorSim:
    """Models UExplorerShaderTranslator.cpp's exact translation rules."""
    def __init__(self, mat: dict, input_sig: dict, insts: list):
        self.mat = mat
        self.prim_stride = 44 if (mat and mat.get("_is_ue5")) else 36
        self.input_sig = input_sig
        self.insts = insts
        self.mat_cb = f"cb{mat.get('PsMaterialCbSlot', 1)}"
        self.view_cb = f"cb{mat.get('PsViewCbSlot', 0)}"
        self.eval_cb = mat.get("EvaluatedCbSlots", [])
        self.mpc_cbs = {}
        mpcs = mat.get("ParameterCollections", [])
        mpc_slots = mat.get("PsMpcCbSlots", {})
        if not mpc_slots and mat.get("PsMpcCbSlot", -1) >= 0:
            mpc_slots = {f"cb{mat['PsMpcCbSlot']}": 0}
        for cb_key, mpc_idx in mpc_slots.items():
            if 0 <= mpc_idx < len(mpcs):
                mpc_path = mpcs[mpc_idx].get("MpcJson", "")
                if mpc_path and os.path.exists(mpc_path):
                    mpc_data = json.load(open(mpc_path))
                    sc = [float(s.get("Value", 0.0)) for s in mpc_data.get("ScalarParameters", [])]
                    slots = []
                    for i in range(0, len(sc), 4):
                        chunk = sc[i:i+4]
                        while len(chunk) < 4:
                            chunk.append(0.0)
                        slots.append(chunk)
                    for v in mpc_data.get("VectorParameters", []):
                        val = list(v.get("Value", [0.0, 0.0, 0.0, 0.0]))
                        while len(val) < 4:
                            val.append(0.0)
                        slots.append(val[:4])
                    self.mpc_cbs[cb_key] = slots
        self.cb_names = mat.get("CbSlotParamNames", {})
        self.reg_values: Dict[str, Node] = {}
        self.pow_conds = set()
        self.pow_log_bases: Dict[str, Node] = {}
        self.compare_conds: Dict[str, tuple] = {}
        self.prim_offsets: Dict[str, int] = {}
        self.cur_dst_mask = ""
        self.cur_opcode = ""

    def apply_mask(self, n: Node, swiz: str) -> Node:
        if n.is_bp:
            return n
        if len(swiz) == 1 and n.ch == 1:
            return n
        if swiz == "xyz" and n.ch == 3:
            return n
        if swiz == "xyzw" and n.ch == 4:
            return n
        return Node("mask", (n, swiz), len(swiz), n.is_sel)

    def combine(self, a: Node, b: Node) -> Node:
        if a.is_bp and b.is_bp:
            return a
        return Node("combine", (a, b), min(4, a.ch + b.ch), a.is_sel or b.is_sel)

    def set_reg(self, dst: str, pin: Node):
        base, mask = split_reg_swizzle(dst)
        if not base or base == "null":
            return
        self.pow_conds.discard(base)
        self.pow_log_bases.pop(base, None)
        self.compare_conds.pop(base, None)
        if not mask or mask == "xyzw":
            for k in list(self.reg_values.keys()):
                if k == base or k.startswith(base + "."):
                    del self.reg_values[k]
            self.reg_values[base] = pin
            return
        for k in list(self.pow_log_bases.keys()):
            if k.startswith(base + ".") and any(c in mask for c in k.split(".")[1]):
                del self.pow_log_bases[k]
        for k in list(self.pow_conds):
            if k.startswith(base + ".") and any(c in mask for c in k.split(".")[1]):
                self.pow_conds.discard(k)
        # Split overlapping aggregates
        for agg, lanes in [("", "xyzw"), (".xyz", "xyz"), (".xzw", "xzw"), (".xyw", "xyw"), (".yzw", "yzw"), (".xy", "xy"), (".yz", "yz"), (".zw", "zw"), (".xz", "xz"), (".xw", "xw"), (".yw", "yw")]:
            if any(c in mask for c in lanes) and (base + agg) in self.reg_values:
                old = self.reg_values.pop(base + agg)
                if lanes != mask:
                    for idx, lc in enumerate(lanes):
                        if lc not in mask and (old.is_bp or old.ch == 1 or idx < old.ch):
                            pres = old if (old.is_bp or old.ch == 1) else self.apply_mask(old, CH_NAMES[idx])
                            self.reg_values[f"{base}.{lc}"] = pres
        for c in mask:
            self.reg_values.pop(f"{base}.{c}", None)
        self.reg_values[f"{base}.{mask}"] = pin

    def resolve_reg(self, base: str, swiz: str) -> Optional[Node]:
        eff = swiz
        if eff and all(c == eff[0] for c in eff) and len(eff) > 1 and not self.cur_opcode.startswith("sample") and self.cur_opcode != "dp4":
            eff = eff[0]
        if not eff:
            return self.reg_values.get(base)
        if eff == "xyzw" and base in self.reg_values:
            return self.reg_values[base]
        if f"{base}.{eff}" in self.reg_values:
            return self.reg_values[f"{base}.{eff}"]
        if base in self.reg_values:
            w = self.reg_values[base]
            return w if w.is_bp else self.apply_mask(w, eff)
        if len(eff) == 1:
            for agg, lanes in [(".xyz", "xyz"), (".xzw", "xzw"), (".xyw", "xyw"), (".yzw", "yzw"), (".xy", "xy"), (".yz", "yz"), (".zw", "zw"), (".xz", "xz"), (".xw", "xw"), (".yw", "yw")]:
                if eff in lanes and (base + agg) in self.reg_values:
                    sub = self.reg_values[base + agg]
                    return sub if (sub.is_bp or sub.ch == 1) else self.apply_mask(sub, CH_NAMES[lanes.index(eff)])
            return None
        for agg, lanes in [(".xyz", "xyz"), (".xzw", "xzw"), (".xyw", "xyw"), (".yzw", "yzw"), (".xy", "xy"), (".yz", "yz"), (".zw", "zw"), (".xz", "xz"), (".xw", "xw"), (".yw", "yw")]:
            if (base + agg) in self.reg_values and all(c in lanes for c in eff):
                sub = self.reg_values[base + agg]
                if sub.is_bp:
                    return sub
                ls = "".join(CH_NAMES[lanes.index(c)] for c in eff)
                return self.apply_mask(sub, ls)
        acc = self.resolve_reg(base, eff[0])
        for c in eff[1:]:
            nxt = self.resolve_reg(base, c)
            if acc is None or nxt is None:
                return None
            acc = self.combine(acc, nxt)
        return acc

    def resolve_op(self, raw: str) -> Node:
        raw = raw.strip()
        neg = raw.startswith("-")
        if neg:
            raw = raw[1:]
        b_abs = raw.startswith("|") and raw.endswith("|")
        if b_abs:
            raw = raw[1:-1]

        res = Node("const", (0.0, 0.0, 0.0, 0.0), 1, False, True)
        if raw.startswith("l(") and raw.endswith(")"):
            vals = [float(int(x.strip(), 16)) if x.strip().startswith("0x") else float(x.strip())
                    for x in raw[2:-1].split(",")]
            if len(vals) == 4 and self.cur_opcode == "dp2":
                vals = vals[:2]
            elif len(vals) == 4 and self.cur_opcode == "dp3":
                vals = vals[:3]
            elif len(vals) == 4 and self.cur_dst_mask and self.cur_dst_mask != "xyzw" and not self.cur_opcode.startswith("dp"):
                vals = [vals[SWIZ_MAP[c]] for c in self.cur_dst_mask]
            ch = len(vals)
            while len(vals) < 4:
                vals.append(vals[-1] if vals else 0.0)
            res = Node("const", tuple(vals[:4]), ch)
        else:
            base, swiz = split_reg_swizzle(raw)
            eff = compute_eff_swizzle(swiz, self.cur_dst_mask, self.cur_opcode)
            if base in self.input_sig:
                sem, idx = self.input_sig[base]
                if sem.upper() == "SV_POSITION":
                    return Node("const", (0.0,)*4, 1, False, True)
                if sem == "COLOR":
                    res = self.apply_mask(Node("vcol", (), 3), eff or "xyzw")
                elif sem == "TEXCOORD" and idx == 0:
                    res = self.apply_mask(Node("uv0", (), 2), eff or "xy")
                elif sem == "TEXCOORD" and idx == 1:
                    res = self.apply_mask(Node("uv2", (), 2), eff or "xy")
                elif sem == "TEXCOORD" and idx == 2:
                    res = self.apply_mask(Node("uv4", (), 2), eff or "xy")
                elif sem == "TEXCOORD" and idx == 10:
                    res = self.apply_mask(Node("vtang", (), 3), eff or "xyz")
                elif sem == "TEXCOORD" and idx == 11:
                    res = self.apply_mask(Node("vnorm", (), 3), eff or "xyz")
                else:
                    res = Node("const", (0.0,)*4, 1, False, True)
            elif base.startswith(self.view_cb + "["):
                if eff and all(c == eff[0] for c in eff):
                    eff = eff[0]
                slot = int(base[len(self.view_cb)+1:-1])
                if slot == 142 and ("z" in eff or "w" in eff):
                    res = Node("time", (), 1)
                elif slot == 138:
                    res = Node("const", (1.0 if eff == "w" else 0.0,)*4, 1)
                else:
                    return Node("const", (0.0,)*4, 1, False, True)
            elif base.startswith(self.mat_cb + "["):
                slot = int(base[len(self.mat_cb)+1:-1])
                vec = list(self.eval_cb[slot]) if slot < len(self.eval_cb) else [0.0]*4
                name = self.cb_names.get(str(slot), "")
                if name.lower() == "selectioncolor":
                    res = Node("const", (0.0,)*4, 3, True, False)
                else:
                    eff_m = eff or "xyzw"
                    if all(c == eff_m[0] for c in eff_m):
                        eff_m = eff_m[0]
                    if len(eff_m) == 1:
                        cn = self.cb_names.get(f"{slot}.{eff_m}", "")
                        if cn.lower() in ("selectioncolor", "selectioncolor.a"):
                            res = Node("const", (0.0,)*4, 1, True, False)
                        else:
                            v = vec[SWIZ_MAP[eff_m]]
                            res = Node("const", (v, v, v, v), 1)
                    else:
                        vnode = Node("const", (vec[0], vec[1], vec[2], vec[3]), 3)
                        res = self.apply_mask(vnode, eff_m)
            else:
                got = self.resolve_reg(base, compute_eff_swizzle(swiz, self.cur_dst_mask, self.cur_opcode))
                if got is not None:
                    res = got

        if b_abs and not res.is_bp:
            res = Node("abs", (res,), res.ch, res.is_sel)
        if neg and not res.is_bp:
            res = Node("neg", (res,), res.ch, res.is_sel)
        return res

    def build(self) -> Dict[str, Node]:
        i = 0
        skip_depth = 0
        while i < len(self.insts):
            op, sat, args, _ = self.insts[i]
            if op == "if_nz":
                skip_depth += 1
                i += 1
                continue
            elif op == "endif":
                skip_depth = max(0, skip_depth - 1)
                i += 1
                continue
            if skip_depth > 0:
                i += 1
                continue

            self.cur_opcode = op
            _, self.cur_dst_mask = split_reg_swizzle(args[0]) if args else ("", "")

            # WorldPosition & CameraVector boilerplate patterns
            if op == "add" and len(args) >= 3 and args[2].startswith(f"-{self.view_cb}[70]"):
                self.set_reg(args[0], Node("wpos", (), 3))
                i += 1
                continue
            if op == "mul" and len(args) >= 3 and i >= 2 and self.insts[i-1][0] == "rsq" and self.insts[i-2][0] == "dp3":
                if args[2].startswith("-r") and self.insts[i-2][2][1].startswith("-r"):
                    self.set_reg(args[0], Node("cam", (), 3))
                    i += 1
                    continue
            if op == "imul":
                base_r, mask_r = split_reg_swizzle(args[1])
                for lc in (mask_r or "xyzw"):
                    self.prim_offsets[f"{base_r}.{lc}"] = 0
                i += 1
                continue
            if op == "imad" and len(args) >= 4 and args[3].startswith("l(") and args[3].endswith(")"):
                vals = [int(float(x.strip())) for x in args[3][2:-1].split(",")]
                base_r, _ = split_reg_swizzle(args[0])
                for idx, lc in enumerate(self.cur_dst_mask or "xyzw"):
                    if idx < len(vals):
                        self.prim_offsets[f"{base_r}.{lc}"] = vals[idx]
                i += 1
                continue
            if op == "ld_structured_indexable":
                off = self.prim_offsets.get(args[1], -1)
                if off == 5:
                    self.set_reg(args[0], Node("opos", (), 3))
                elif off == 0:
                    self.set_reg(args[0], self.apply_mask(Node("oscale", (), 3), "x"))
                elif off == 2:
                    self.set_reg(args[0], self.apply_mask(Node("oscale", (), 3), "z"))
                else:
                    self.set_reg(args[0], Node("const", (0,)*4, 1, False, True))
                i += 1
                continue
            if op == "dp3" and i + 1 < len(self.insts) and self.insts[i+1][0] == "sqrt":
                s_base, _ = split_reg_swizzle(args[1].lstrip("-"))
                sub_n = self.reg_values.get(s_base) or self.reg_values.get(s_base + ".xyz")
                if sub_n and sub_n.op == "mask" and sub_n.args[0].op == "oscale":
                    self.set_reg(self.insts[i+1][2][0], sub_n)
                    i += 2
                    continue

            # Idiom 2: ge + log + mul + exp
            if op == "ge" and i + 3 < len(self.insts) and self.insts[i+1][0] == "log" and self.insts[i+2][0] == "mul" and self.insts[i+3][0] == "exp":
                base_pin = self.resolve_op(self.insts[i+1][2][1])
                ld_b, ld_m = split_reg_swizzle(self.insts[i+1][2][0])
                m1_b, _ = split_reg_swizzle(self.insts[i+2][2][1])
                exp_arg = self.insts[i+2][2][2] if m1_b == ld_b else self.insts[i+2][2][1]
                exp_pin = self.resolve_op(exp_arg)
                p = Node("pow", (base_pin, exp_pin), max(base_pin.ch, exp_pin.ch))
                if self.insts[i+3][1]:
                    p = Node("sat", (p,), p.ch)
                self.set_reg(self.insts[i+3][2][0], p)
                ed_b, ed_m = split_reg_swizzle(self.insts[i+3][2][0])
                if ld_b != ed_b or (ld_m and ed_m and not any(c in ed_m for c in ld_m)):
                    self.pow_log_bases[self.insts[i+1][2][0]] = base_pin
                self.pow_conds.add(args[0])
                self.pow_conds.add(split_reg_swizzle(args[0])[0])
                i += 4
                continue

            # Idiom 2b
            if op == "mul" and i + 1 < len(self.insts) and self.insts[i+1][0] == "exp" and (args[1] in self.pow_log_bases or args[2] in self.pow_log_bases):
                lb = self.pow_log_bases.get(args[1]) or self.pow_log_bases.get(args[2])
                exp_arg = args[2] if args[1] in self.pow_log_bases else args[1]
                exp_pin = self.resolve_op(exp_arg)
                p = Node("pow", (lb, exp_pin), max(lb.ch, exp_pin.ch))
                if self.insts[i+1][1]:
                    p = Node("sat", (p,), p.ch)
                self.set_reg(self.insts[i+1][2][0], p)
                i += 2
                continue

            out = None
            if op == "mov":
                out = self.resolve_op(args[1])
            elif op == "movc":
                if args[1] in self.pow_conds:
                    out = self.resolve_op(args[3])
                elif args[1] in self.compare_conds:
                    cmp_op, ca, cb = self.compare_conds[args[1]]
                    vt, vf = self.resolve_op(args[2]), self.resolve_op(args[3])
                    out = Node("if", (cmp_op, ca, cb, vt, vf), max(vt.ch, vf.ch))
                else:
                    out = self.resolve_op(args[3])
            elif op in ("ge", "lt", "eq", "ne"):
                ca, cb = self.resolve_op(args[1]), self.resolve_op(args[2])
                self.compare_conds[args[0]] = (op, ca, cb)
                self.compare_conds[split_reg_swizzle(args[0])[0]] = (op, ca, cb)
                i += 1
                continue
            elif op in ("add", "mul", "div", "min", "max"):
                a, b = self.resolve_op(args[1]), self.resolve_op(args[2])
                if a.is_bp and not b.is_bp:
                    out = b
                elif b.is_bp and not a.is_bp:
                    out = a
                elif a.is_bp and b.is_bp:
                    out = a
                else:
                    out = Node(op, (a, b), max(a.ch, b.ch))
            elif op == "mad":
                a, b, c = self.resolve_op(args[1]), self.resolve_op(args[2]), self.resolve_op(args[3])
                if a.is_bp or b.is_bp:
                    out = c if not c.is_bp else a
                else:
                    prod = Node("mul", (a, b), max(a.ch, b.ch))
                    out = prod if c.is_bp else Node("add", (prod, c), max(prod.ch, c.ch))
            elif op in ("dp2", "dp3"):
                a, b = self.resolve_op(args[1]), self.resolve_op(args[2])
                if a.is_bp:
                    a = Node("vnorm", (), 3)
                if b.is_bp:
                    b = Node("vnorm", (), 3)
                out = Node(op, (a, b), 1)
            elif op in ("sqrt", "frc", "round_pi", "round_ni", "round_ne", "log", "exp"):
                a = self.resolve_op(args[1])
                mop = {"round_pi": "ceil", "round_ni": "floor", "round_ne": "round", "log": "log2", "exp": "exp2"}.get(op, op)
                out = Node(mop, (a,), a.ch)
            elif op == "rsq":
                a = self.resolve_op(args[1])
                out = Node("div", (Node("const", (1.0,)*4, 1), Node("sqrt", (a,), a.ch)), a.ch)
            elif op == "sincos":
                ang = self.resolve_op(args[2])
                if args[0] != "null":
                    self.set_reg(args[0], Node("sin", (ang,), ang.ch))
                if args[1] != "null":
                    self.set_reg(args[1], Node("cos", (ang,), ang.ch))
                i += 1
                continue
            elif op.startswith("sample"):
                uv = self.resolve_op(args[1])
                tb, ts = split_reg_swizzle(args[2])
                _, dm = split_reg_swizzle(args[0])
                ts = ts or "xyzw"
                dm = dm or "xyzw"
                seq = "".join(ts[SWIZ_MAP[c]] for c in dm)
                if len(seq) == 1:
                    pin = {"x": "R", "y": "G", "z": "B", "w": "A"}[seq]
                    out = Node("tex", (tb, uv, pin), 1)
                elif seq in ("xyz", "xyzw"):
                    out = Node("tex", (tb, uv, "RGB"), 3)
                else:
                    acc = Node("tex", (tb, uv, {"x": "R", "y": "G", "z": "B", "w": "A"}[seq[0]]), 1)
                    for ch in seq[1:]:
                        acc = self.combine(acc, Node("tex", (tb, uv, {"x": "R", "y": "G", "z": "B", "w": "A"}[ch]), 1))
                    out = acc

            if out is not None:
                if sat and not out.is_bp:
                    out = Node("sat", (out,), out.ch)
                self.set_reg(args[0], out)
            i += 1
        return self.reg_values


_PROP_ALIASES = {
    "BaseColor": ("BaseColor", "0"),
    "Metallic": ("Metallic", "1"),
    "Specular": ("Specular", "2"),
    "Roughness": ("Roughness", "3"),
    "Anisotropy": ("Anisotropy", "4"),
    "EmissiveColor": ("EmissiveColor", "5"),
    "Opacity": ("Opacity", "6"),
    "OpacityMask": ("OpacityMask", "7"),
    "Normal": ("Normal", "8", "4"),
    "Tangent": ("Tangent", "9"),
    "WorldPositionOffset": ("WorldPositionOffset", "10", "8"),
    "SubsurfaceColor": ("SubsurfaceColor", "11"),
    "CustomData0": ("CustomData0", "12"),
    "CustomData1": ("CustomData1", "13"),
    "AmbientOcclusion": ("AmbientOcclusion", "14", "9"),
    "Refraction": ("Refraction", "15"),
    "PixelDepthOffset": ("PixelDepthOffset", "20"),
    "ShadingModel": ("ShadingModel", "21"),
}


def _find_prop(props: dict, name: str):
    if name in props:
        return props[name]
    for k in _PROP_ALIASES.get(name, ()):
        if k in props:
            return props[k]
    return None


def _extract_rvt_info(mat: dict) -> dict:
    """Extract RVT physical cache texture registers and WorldToUV transform from material metadata."""
    origin = [-130048.0, -130048.0, -10000.0]
    u_axis = [1.0 / 262144.0, 0.0, 0.0]
    v_axis = [0.0, 1.0 / 262144.0, 0.0]
    for a in mat.get("PreshaderSlotAsts", []):
        r = a.get("Root", {})
        if r.get("Op") == "RvtUniform":
            vi = r.get("VectorIndex", -1)
            cv = r.get("ConstValue") or a.get("EvaluatedValue") or [0.0, 0.0, 0.0, 0.0]
            if vi == 0: origin = [float(cv[0]), float(cv[1]), float(cv[2])]
            elif vi == 1: u_axis = [float(cv[0]), float(cv[1]), float(cv[2])]
            elif vi == 2: v_axis = [float(cv[0]), float(cv[1]), float(cv[2])]
    ps_slots = mat.get("PsTextureSlots", {})
    layers: List[str] = []
    saw_pt = False
    for ln in mat.get("PixelShaderAsm", "").splitlines():
        s = ln.strip()
        if s.startswith("ld_indexable") and "(uint" in s:
            saw_pt = True
        elif saw_pt and s.startswith("sample"):
            m_t = re.search(r'\b(t\d+)\b', s)
            if m_t:
                tr = m_t.group(1)
                if tr not in ps_slots and tr not in layers:
                    layers.append(tr)
    while len(layers) < 3:
        nxt = f"t{6 + len(layers)}" if not layers else f"t{(int(layers[-1][1:]) + 1) if layers[-1][1:].isdigit() else 6 + len(layers)}"
        if nxt not in layers:
            layers.append(nxt)
    ev = mat.get("EvaluatedCbSlots", [])
    page_scale = [float(ev[0][0]), float(ev[0][1])] if ev and len(ev[0]) >= 2 else [1.0, 1.0]
    tile_scale = [float(ev[0][2]), float(ev[0][3])] if ev and len(ev[0]) >= 4 else [1.0, 1.0]
    return {"layers": layers[:3], "origin": origin, "u_axis": u_axis, "v_axis": v_axis, "page_scale": page_scale, "tile_scale": tile_scale}


def eval_cpp_graph(graph: dict, mat: dict, env: dict, prop_key: str = "EmissiveColor") -> List[float]:
    nodes = {n["id"]: n for n in graph.get("Nodes", [])}
    props = graph.get("Props", {})
    root_entry = _find_prop(props, prop_key)
    if root_entry is None:
        return [0.0, 0.0, 0.0, 0.0]
    is_vs_eval = (prop_key == "WorldPositionOffset")
    tex_slots = mat.get("PsTextureSlots", {})
    name_to_t = {v: k for k, v in tex_slots.items()}
    param_to_t = {v: k for k, v in mat.get("PsTextureParamNames", {}).items()}
    memo = {}

    def get_in(n, dst_pin, default_val=0.0):
        for link in n.get("in", []):
            if not dst_pin or link["dst"].lower() == dst_pin.lower():
                if link["id"] in nodes:
                    return eval_n(link["id"], link["src"])
        return [default_val]*4, 1

    def has_in(n, dst_pin):
        return any(l["dst"].lower() == dst_pin.lower() and l["id"] in nodes for l in n.get("in", []))

    def slice_pin(val, src_ch, pin):
        p = pin.upper()
        if p in ("R", "X"): return [val[0]]*4, 1
        if p in ("G", "Y"): return [val[1]]*4, 1
        if p in ("B", "Z"): return [val[2]]*4, 1
        if p in ("A", "W"): return [val[3]]*4, 1
        if p == "RGB": return [val[0], val[1], val[2], val[0]], 3
        if p == "PIXELPOSITION": return [val[0] * 1920.0, val[1] * 1080.0, 0.0, 0.0], 2
        return val, src_ch

    def eval_n(nid, pin=""):
        n = nodes[nid]
        c = n["cls"]
        is_rvt = c in ("UMaterialExpressionRuntimeVirtualTextureSample", "UMaterialExpressionRuntimeVirtualTextureSampleParameter")
        rvt_key = (pin or "basecolor").lower()
        if is_rvt and (nid, rvt_key) in memo:
            return memo[(nid, rvt_key)]
        if not is_rvt and (nid, "") in memo:
            return slice_pin(memo[(nid, "")][0], memo[(nid, "")][1], pin)
        ch = 1
        res = [0.0, 0.0, 0.0, 0.0]
        if c == "UMaterialExpressionNamedRerouteUsage":
            decl_id = n.get("decl", -1)
            if decl_id in nodes:
                v, dc = eval_n(decl_id, pin)
                return v, dc
        elif c == "UMaterialExpressionNamedRerouteDeclaration":
            res, ch = get_in(n, "Input", 0.0)
        elif c == "UMaterialExpressionConstant":
            r = n["r"]; res = [r, r, r, r]; ch = 1
        elif c == "UMaterialExpressionConstant2Vector":
            res = [n["r"], n["g"], 0.0, 0.0]; ch = 2
        elif c == "UMaterialExpressionConstant3Vector":
            rgb = n["rgb"]; res = [rgb[0], rgb[1], rgb[2], 1.0]; ch = 3
        elif c == "UMaterialExpressionConstant4Vector":
            res = list(n["rgba"]); ch = 4
        elif c == "UMaterialExpressionScalarParameter":
            v = n["val"]; res = [v, v, v, v]; ch = 1
        elif c == "UMaterialExpressionVectorParameter":
            rgba = n["rgba"]; res = list(rgba); ch = 3
        elif c == "UMaterialExpressionCollectionParameter":
            rgba = n["rgba"]; res = list(rgba); ch = n.get("ch", 4)
        elif c == "UMaterialExpressionTextureCoordinate":
            uv = n["uv"]
            if "MD_UI" in str(mat.get("MaterialDomain", "")):
                if uv == 0: res = [env["uv0"][0] * env["uv2"][0], env["uv0"][1] * env["uv2"][1], 0.0, 0.0]
                elif uv == 1: res = [env["uv0"][0], env["uv0"][1], 0.0, 0.0]
                elif uv == 2: res = [env["uv2"][0], env["uv2"][1], 0.0, 0.0]
                else: res = [env["uv4"][0], env["uv4"][1], 0.0, 0.0]
            else:
                if uv == 0: res = [env["uv0"][0], env["uv0"][1], 0.0, 0.0]
                elif uv in (1, 2): res = [env["uv2"][0], env["uv2"][1], 0.0, 0.0]
                else: res = [env["uv4"][0], env["uv4"][1], 0.0, 0.0]
            ch = 2
        elif c == "UMaterialExpressionVertexColor":
            res = list(env["vcol"]); ch = 3
        elif c == "UMaterialExpressionParticleColor":
            res = [1.0, 1.0, 1.0, 1.0]; ch = 4
        elif c == "UMaterialExpressionParticleRandom":
            res = [0.5, 0.5, 0.5, 0.5]; ch = 1
        elif c == "UMaterialExpressionParticleMacroUV":
            suv = [(-env["cam"][0]*200.0) / 1920.0, (-env["cam"][1]*200.0) / 1080.0]
            res = [(suv[0] - 0.5) * 2.0 - 0.5, (suv[1] - 0.5) * (-2.0) - 0.5, 0.0, 0.0]; ch = 2
        elif c == "UMaterialExpressionDynamicParameter":
            res = [1.0, 1.0, 1.0, 1.0]; ch = 4
        elif c == "UMaterialExpressionCameraPositionWS":
            res = [env["wpos"][0] + env["cam"][0]*200.0, env["wpos"][1] + env["cam"][1]*200.0, env["wpos"][2] + env["cam"][2]*200.0, 1.0]; ch = 3
        elif c == "UMaterialExpressionScreenPosition":
            res = [(-env["cam"][0]*200.0) / 1920.0, (-env["cam"][1]*200.0) / 1080.0, 0.0, 0.0]; ch = 2
        elif c == "UMaterialExpressionPixelDepth":
            res = [200.0, 200.0, 200.0, 200.0]; ch = 1
        elif c == "UMaterialExpressionDepthFade":
            op_v, _ = get_in(n, "InOpacity", n.get("op", 1.0)) if has_in(n, "InOpacity") else ([n.get("op", 1.0)]*4, 1)
            fd_v, _ = get_in(n, "FadeDistance", n.get("fd", 100.0)) if has_in(n, "FadeDistance") else ([n.get("fd", 100.0)]*4, 1)
            fade = max(0.0, min(1.0, (200.0 - 200.0) / max(fd_v[0], 1e-5)))
            res = [op_v[i] * fade for i in range(4)]; ch = 1
        elif c == "UMaterialExpressionTransform":
            v, ch = get_in(n, "", 0.0)
            st, dt = n.get("st", 1), n.get("dt", 2)
            if st == 1 and dt == 2:
                res = [v[i] * env["obj_scale"][i] if i < 3 else v[i] for i in range(4)]
            elif st == 2 and dt == 1:
                res = [v[i] / env["obj_scale"][i] if i < 3 else v[i] for i in range(4)]
            else:
                res = list(v)
        elif c in ("UMaterialExpressionVertexNormalWS", "UMaterialExpressionPixelNormalWS"):
            res = [0.0, 0.0, 1.0, 1.0]; ch = 3
        elif c == "UMaterialExpressionVertexTangentWS":
            res = [1.0, 0.0, 0.0, 0.0]; ch = 3
        elif c == "UMaterialExpressionCameraVectorWS":
            res = list(env["cam"]) + [0.0]; ch = 3
        elif c == "UMaterialExpressionWorldPosition":
            res = list(env["wpos"]) + [0.0]; ch = 3
        elif c in ("UMaterialExpressionObjectPositionWS", "UMaterialExpressionActorPositionWS"):
            res = list(env["obj_pos"]) + [0.0]; ch = 3
        elif c == "UMaterialExpressionObjectRadius":
            res = [100.0, 100.0, 100.0, 100.0]; ch = 1
        elif c == "UMaterialExpressionViewProperty":
            prop_id = int(n.get("prop", 0))
            if prop_id in (0, 3):
                res = [1920.0, 1080.0, 0.0, 0.0]; ch = 2
            elif prop_id == 19:
                v142 = env["view_cb"].get(142, [0.0, 0.0, 0.0, 0.0])
                res = [float(v142[0])] * 4; ch = 1
            else:
                res = [1.0, 1.0, 0.0, 0.0]; ch = 1
        elif c == "UMaterialExpressionTime":
            res = [env["time"]]*4; ch = 1
        elif c == "UMaterialExpressionTwoSidedSign":
            res = [1.0]*4; ch = 1
        elif c in ("UMaterialExpressionTextureSampleParameter2D", "UMaterialExpressionTextureSample"):
            if has_in(n, "UVs"):
                uv_v, _ = get_in(n, "UVs", 0.0)
            elif has_in(n, "Coordinates"):
                uv_v, _ = get_in(n, "Coordinates", 0.0)
            else:
                uv_v = [env["uv0"][0], env["uv0"][1], 0.0, 0.0]
            tb = param_to_t.get(n.get("param", n.get("name", "")), "") or param_to_t.get(n.get("tex", ""), "") or name_to_t.get(n.get("tex", ""), "t1")
            if is_vs_eval:
                vs_slots = mat.get("VsTextureSlots", {})
                vs_pnames = mat.get("VsTextureParamNames", {})
                vs_name_to_t = {v: k for k, v in vs_slots.items()}
                vs_param_to_t = {v: k for k, v in vs_pnames.items()}
                tb = vs_param_to_t.get(n.get("param", n.get("name", "")), "") or vs_name_to_t.get(n.get("tex", ""), tb)
            t = env["sample_fn"](tb, uv_v[0], uv_v[1], is_vs_eval)
            if n.get("stype") == 3:
                t = [t[0]*2.0-1.0, t[1]*2.0-1.0, t[2]*2.0-1.0, t[3]]
            res = t; ch = 3
        elif c in ("UMaterialExpressionRuntimeVirtualTextureSample", "UMaterialExpressionRuntimeVirtualTextureSampleParameter"):
            rvt_info = _extract_rvt_info(mat)
            if has_in(n, "Coordinates"):
                uv_v, _ = get_in(n, "Coordinates", 0.0)
                ru, rv = uv_v[0], uv_v[1]
            else:
                wp_v, _ = get_in(n, "WorldPosition", 0.0) if has_in(n, "WorldPosition") else (list(env["wpos"]) + [0.0], 3)
                d_v = [wp_v[i] - rvt_info["origin"][i] for i in range(3)]
                ru = sum(d_v[i] * rvt_info["u_axis"][i] for i in range(3)) * rvt_info["page_scale"][0]
                rv = sum(d_v[i] * rvt_info["v_axis"][i] for i in range(3)) * rvt_info["page_scale"][1]
            ru = max(0.0, min(0.999985, ru)) * rvt_info["tile_scale"][0]
            rv = max(0.0, min(0.999985, rv)) * rvt_info["tile_scale"][1]
            ru = ru - math.floor(ru)
            rv = rv - math.floor(rv)
            layers = rvt_info["layers"]
            s0 = env["sample_fn"](layers[0], ru, rv, is_vs_eval)
            s1 = env["sample_fn"](layers[1], ru, rv, is_vs_eval)
            s2 = env["sample_fn"](layers[2], ru, rv, is_vs_eval)
            mt = int(n.get("mt", 0))
            if rvt_key == "specular":
                v = s2[0] if mt in (4, 5) else s1[0]
                res = [v, v, v, v]; ch = 1
            elif rvt_key == "roughness":
                v = s2[1] if mt in (4, 5) else s1[1]
                res = [v, v, v, v]; ch = 1
            elif rvt_key == "mask":
                res = [s2[3], s2[3], s2[3], s2[3]]; ch = 1
            elif rvt_key == "normal":
                nx = s1[0] * (255.0 / 127.0) - 1.0
                ny = s1[1] * (255.0 / 127.0) - 1.0
                sz = s2[2] * 2.0 - 1.0
                nz = math.sqrt(max(0.0, 1.0 - (nx * nx + ny * ny))) * sz
                res = [nx, ny, nz, 1.0]; ch = 3
            elif mt in (4, 5):
                sc = 1.0 / (s0[2] * 31.875 + 1.0)
                co = (s0[0] - 128.0 / 255.0) * sc
                cg = (s0[1] - 128.0 / 255.0) * sc
                y = s0[3]
                res = [y + co - cg, y + cg, y - co - cg, 1.0]; ch = 3
            else:
                res = [s0[0], s0[1], s0[2], 1.0]; ch = 3
            memo[(nid, rvt_key)] = (res, ch)
            return res, ch
        elif c == "UMaterialExpressionSceneTexture":
            if has_in(n, "UVs"):
                uv_v, _ = get_in(n, "UVs", 0.0)
            elif has_in(n, "Coordinates"):
                uv_v, _ = get_in(n, "Coordinates", 0.0)
            else:
                uv_v = [(-env["cam"][0]*200.0) / 1920.0, (-env["cam"][1]*200.0) / 1080.0, 0.0, 0.0]
            stid = n.get("stid", 14)
            if stid in (1, 13):
                res = [200.0, 200.0, 200.0, 200.0]
            elif stid == 14:
                loose = mat.get("PsLooseTextureRegs", ["t3"])
                tb = loose[0] if loose else "t3"
                res = env["sample_fn"](tb, uv_v[0], uv_v[1], False)
            else:
                res = env["sample_fn"]("t0", uv_v[0], uv_v[1], False)
            ch = 4
        elif c == "UMaterialExpressionSceneColor":
            if has_in(n, "Input"):
                uv_v, _ = get_in(n, "Input", 0.0)
            else:
                uv_v = [(-env["cam"][0]*200.0) / 1920.0, (-env["cam"][1]*200.0) / 1080.0, 0.0, 0.0]
            res = env["sample_fn"]("t0", uv_v[0], uv_v[1], False); ch = 4
        elif c == "UMaterialExpressionShadingModel":
            v = float(n.get("sm", 1)); res = [v, v, v, v]; ch = 1
        elif c == "UMaterialExpressionDDX":
            _, ch = get_in(n, "Value", 0.0); res = [0.0005, 0.0, 0.0, 0.0]
        elif c == "UMaterialExpressionDDY":
            _, ch = get_in(n, "Value", 0.0); res = [0.0, 0.0005, 0.0, 0.0]
        elif c == "UMaterialExpressionComponentMask":
            sv, _ = get_in(n, "", 0.0)
            m = n["mask"]
            out = []
            for idx_m, flag in enumerate(m):
                if flag: out.append(sv[idx_m])
            ch = max(1, len(out))
            while len(out) < 4: out.append(out[-1] if out else 0.0)
            res = out[:4]
        elif c == "UMaterialExpressionAppendVector":
            a, ca = get_in(n, "A", 0.0)
            b, cb = get_in(n, "B", 0.0)
            out = (a[:ca] + b[:cb] + [0.0]*4)[:4]
            res = out; ch = min(4, ca + cb)
        elif c == "UMaterialExpressionAdd":
            a, ca = get_in(n, "A", n["ca"]); b, cb = get_in(n, "B", n["cb"])
            ch = max(ca, cb); res = [a[i] + b[i] for i in range(4)]
        elif c == "UMaterialExpressionSubtract":
            a, ca = get_in(n, "A", n["ca"]); b, cb = get_in(n, "B", n["cb"])
            ch = max(ca, cb); res = [a[i] - b[i] for i in range(4)]
        elif c == "UMaterialExpressionMultiply":
            a, ca = get_in(n, "A", n["ca"]); b, cb = get_in(n, "B", n["cb"])
            ch = max(ca, cb); res = [a[i] * b[i] for i in range(4)]
        elif c == "UMaterialExpressionDivide":
            a, ca = get_in(n, "A", n["ca"]); b, cb = get_in(n, "B", n["cb"])
            ch = max(ca, cb); res = [a[i] / b[i] if abs(b[i]) > 1e-12 else 0.0 for i in range(4)]
        elif c == "UMaterialExpressionMin":
            a, ca = get_in(n, "A", n["ca"]); b, cb = get_in(n, "B", n["cb"])
            ch = max(ca, cb); res = [min(a[i], b[i]) for i in range(4)]
        elif c == "UMaterialExpressionMax":
            a, ca = get_in(n, "A", n["ca"]); b, cb = get_in(n, "B", n["cb"])
            ch = max(ca, cb); res = [max(a[i], b[i]) for i in range(4)]
        elif c == "UMaterialExpressionClamp":
            x, cx = get_in(n, "Input", 0.0)
            mn, _ = get_in(n, "Min", n.get("cmin", 0.0))
            mx, _ = get_in(n, "Max", n.get("cmax", 1.0))
            cmode = n.get("cmode", 0)
            ch = cx
            if cmode == 1: res = [max(mn[i], x[i]) for i in range(4)]
            elif cmode == 2: res = [min(mx[i], x[i]) for i in range(4)]
            else: res = [min(mx[i], max(mn[i], x[i])) for i in range(4)]
        elif c == "UMaterialExpressionPower":
            a, ca = get_in(n, "Base", 0.0)
            exp_val, cb = get_in(n, "Exp", n["ce"]) if has_in(n, "Exp") else get_in(n, "Exponent", n["ce"])
            ch = max(ca, cb); res = [0.0 if a[i] <= 0.0 else math.pow(a[i], exp_val[i]) for i in range(4)]
        elif c == "UMaterialExpressionLinearInterpolate":
            a, ca = get_in(n, "A", n["ca"]); b, cb = get_in(n, "B", n["cb"]); al, _ = get_in(n, "Alpha", n["cal"])
            ch = max(ca, cb); res = [a[i] + (b[i] - a[i]) * al[i] for i in range(4)]
        elif c == "UMaterialExpressionDotProduct":
            a, ca = get_in(n, "A", 0.0); b, cb = get_in(n, "B", 0.0)
            lanes = max(ca, cb); d = sum(a[i]*b[i] for i in range(lanes))
            res = [d]*4; ch = 1
        elif c == "UMaterialExpressionCrossProduct":
            a, _ = get_in(n, "A", 0.0); b, _ = get_in(n, "B", 0.0)
            res = [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0], 0.0]; ch = 3
        elif c == "UMaterialExpressionNormalize":
            a, ch = get_in(n, "VectorInput", 0.0)
            l = math.sqrt(sum(a[i]*a[i] for i in range(ch)))
            res = [a[i]/l if l > 1e-12 else 0.0 for i in range(4)]
        elif c == "UMaterialExpressionDistance":
            a, ca = get_in(n, "A", 0.0); b, cb = get_in(n, "B", 0.0)
            lanes = max(ca, cb)
            d = math.sqrt(sum((a[i]-b[i])**2 for i in range(lanes)))
            res = [d]*4; ch = 1
        elif c == "UMaterialExpressionPanner":
            coord, _ = get_in(n, "Coordinate", 0.0) if has_in(n, "Coordinate") else ([env["uv0"][0], env["uv0"][1], 0.0, 0.0], 2)
            t, _ = get_in(n, "Time", env["time"]) if has_in(n, "Time") else ([env["time"]]*4, 1)
            spd, _ = get_in(n, "Speed", 0.0) if has_in(n, "Speed") else ([n.get("sx", 0.0), n.get("sy", 0.0), 0.0, 0.0], 2)
            res = [coord[0] + t[0]*spd[0], coord[1] + t[0]*spd[1], 0.0, 0.0]; ch = 2
        elif c == "UMaterialExpressionDesaturation":
            a, _ = get_in(n, "Input", 0.0)
            fr, _ = get_in(n, "Fraction", 1.0)
            lf = n.get("luma", [0.3, 0.59, 0.11])
            l = a[0]*lf[0] + a[1]*lf[1] + a[2]*lf[2]
            res = [a[i] + (l - a[i]) * fr[0] for i in range(3)] + [a[3]]; ch = 3
        elif c == "UMaterialExpressionFresnel":
            ex, _ = get_in(n, "ExponentIn", n.get("ce", 5.0))
            f0, _ = get_in(n, "BaseReflectFractionIn", n.get("f0", 0.04))
            nrm, _ = get_in(n, "Normal", 0.0) if has_in(n, "Normal") else ([0.0, 0.0, 1.0, 0.0], 3)
            ndotv = max(0.0, min(1.0, sum(nrm[i]*env["cam"][i] for i in range(3))))
            v = f0[0] + (1.0 - f0[0]) * math.pow(1.0 - ndotv, ex[0])
            res = [v]*4; ch = 1
        elif c == "UMaterialExpressionSaturate":
            a, ch = get_in(n, "", 0.0); res = [min(1.0, max(0.0, a[i])) for i in range(4)]
        elif c == "UMaterialExpressionAbs":
            a, ch = get_in(n, "", 0.0); res = [abs(a[i]) for i in range(4)]
        elif c == "UMaterialExpressionOneMinus":
            a, ch = get_in(n, "", 0.0); res = [1.0 - a[i] for i in range(4)]
        elif c == "UMaterialExpressionFrac":
            a, ch = get_in(n, "", 0.0); res = [a[i] - math.floor(a[i]) for i in range(4)]
        elif c == "UMaterialExpressionFloor":
            a, ch = get_in(n, "", 0.0); res = [float(math.floor(a[i])) for i in range(4)]
        elif c == "UMaterialExpressionCeil":
            a, ch = get_in(n, "", 0.0); res = [float(math.ceil(a[i])) for i in range(4)]
        elif c == "UMaterialExpressionRound":
            a, ch = get_in(n, "", 0.0); res = [float(round(a[i])) for i in range(4)]
        elif c == "UMaterialExpressionTruncate":
            a, ch = get_in(n, "", 0.0); res = [float(math.trunc(a[i])) for i in range(4)]
        elif c == "UMaterialExpressionFmod":
            a, ca = get_in(n, "A", 0.0); b, cb = get_in(n, "B", 1.0)
            ch = max(ca, cb); res = [math.fmod(a[i], b[i]) if abs(b[i]) > 1e-12 else 0.0 for i in range(4)]
        elif c == "UMaterialExpressionSquareRoot":
            a, ch = get_in(n, "", 0.0); res = [math.sqrt(max(0.0, a[i])) for i in range(4)]
        elif c == "UMaterialExpressionLogarithm2":
            a, ch = get_in(n, "X", 1.0) if has_in(n, "X") else get_in(n, "", 1.0); res = [math.log2(max(1e-12, a[i])) for i in range(4)]
        elif c == "UMaterialExpressionSine":
            a, ch = get_in(n, "", 0.0); k = 1.0 if abs(n["per"] - 2.0 * math.pi) < 1e-5 else (2.0 * math.pi) / max(1e-6, n["per"])
            res = [math.sin(a[i] * k) for i in range(4)]
        elif c == "UMaterialExpressionCosine":
            a, ch = get_in(n, "", 0.0); k = 1.0 if abs(n["per"] - 2.0 * math.pi) < 1e-5 else (2.0 * math.pi) / max(1e-6, n["per"])
            res = [math.cos(a[i] * k) for i in range(4)]
        elif c == "UMaterialExpressionIf":
            a, _ = get_in(n, "A", 0.0); b, _ = get_in(n, "B", n["cb"])
            gt, ct = get_in(n, "AGreaterThanB", 0.0)
            eq, _ = get_in(n, "AEqualsB", 0.0) if has_in(n, "AEqualsB") else (gt, ct)
            lt, cl = get_in(n, "ALessThanB", 0.0)
            ch = max(ct, cl)
            res = gt if a[0] > b[0] else lt if a[0] < b[0] else eq
        memo[(nid, "")] = (res, ch)
        return slice_pin(res, ch, pin)

    return eval_n(root_entry["id"], root_entry["pin"])[0]


def eval_vs_wpo(mat: dict, env: dict) -> Optional[List[float]]:
    vs_asm = mat.get("VertexShaderAsm", "")
    if not vs_asm:
        return None
    vs_lines = vs_asm.splitlines()
    vs_sig, vs_insts, vs_icb = parse_asm(vs_lines, return_icb=True)
    sv_reg = "o5"
    for ln in vs_lines:
        s = ln.strip()
        if s.startswith("dcl_output_siv") and "position" in s:
            sv_reg = s.split()[1].split(".")[0].split(",")[0]
            break
    vs_env = dict(env)
    # Skip non-mesh particle GPU-sprite VS lacking ATTRIBUTE0 position (cannot compare against LocalVF without particle buffers)
    has_attr0 = any(sem == "ATTRIBUTE" and idx == 0 for sem, idx in vs_sig.values())
    if not has_attr0 or (vs_sig.get("v0", ("", -1))[0] == "SV_VertexID" and vs_sig.get("v1", ("", -1))[0] == "SV_InstanceID"):
        return None
    # Skip GPUSkinVertexFactory VS lacking bone matrix palette buffer t0 (ignore unused signature ATTRIBUTE 14 lacking dcl_input)
    dcl_in_regs = set(re.findall(r"^\s*dcl_input(?:_sgv)?\s+(v\d+)\b", vs_asm, flags=re.M))
    if "dcl_resource_buffer" in vs_asm and any(sem == "ATTRIBUTE" and idx == 14 and reg in dcl_in_regs for reg, (sem, idx) in vs_sig.items()):
        return None
    vs_inputs = {}
    local_pos = [(env["wpos"][i] - env["obj_pos"][i]) / env["obj_scale"][i] for i in range(3)] + [1.0]
    has_ism_xform = all(any(sem == "ATTRIBUTE" and idx == k for sem, idx in vs_sig.values()) for k in (8, 9, 10))
    op = env["obj_pos"]
    os_ = env["obj_scale"]
    for reg, (sem, idx) in vs_sig.items():
        if sem == "ATTRIBUTE" and idx == 0: vs_inputs[reg] = local_pos
        elif sem == "ATTRIBUTE" and idx == 1: vs_inputs[reg] = [1.0, 0.0, 0.0, 0.0]
        elif sem == "ATTRIBUTE" and idx == 2: vs_inputs[reg] = [0.0, 0.0, 1.0, 1.0]
        elif sem == "ATTRIBUTE" and idx == 3: vs_inputs[reg] = list(env["vcol"])
        elif sem == "ATTRIBUTE" and idx == 4: vs_inputs[reg] = [env["uv0"][0], env["uv0"][1], 0.0, 0.0]
        elif sem == "ATTRIBUTE" and idx == 5: vs_inputs[reg] = [env["uv0"][0] * 0.5, env["uv0"][1] * 0.5, 0.0, 0.0]
        elif sem == "ATTRIBUTE" and idx == 6: vs_inputs[reg] = [env["uv0"][0] * 0.25, env["uv0"][1] * 0.25, 0.0, 0.0]
        elif has_ism_xform and sem == "ATTRIBUTE" and idx == 8: vs_inputs[reg] = [os_[0], 0.0, 0.0, op[0]]
        elif has_ism_xform and sem == "ATTRIBUTE" and idx == 9: vs_inputs[reg] = [0.0, os_[1], 0.0, op[1]]
        elif has_ism_xform and sem == "ATTRIBUTE" and idx == 10: vs_inputs[reg] = [0.0, 0.0, os_[2], op[2]]
        elif sem == "ATTRIBUTE" and idx == 13: vs_inputs[reg] = [RawU32(0), RawU32(0), RawU32(0), RawU32(0)]
        elif sem == "ATTRIBUTE" and idx == 14: vs_inputs[reg] = list(local_pos)
        elif sem in ("SV_InstanceID", "SV_VertexID"): vs_inputs[reg] = [RawU32(0), RawU32(0), RawU32(0), RawU32(0)]
        else: vs_inputs[reg] = [0.0, 0.0, 0.0, 0.0]
    if not has_ism_xform and "v0" not in vs_inputs:
        vs_inputs["v0"] = local_pos
    vs_env["inputs"] = vs_inputs
    vs_vcb = dict(env["view_cb"])
    vs_vcb[0] = [1, 0, 0, 0]
    vs_vcb[1] = [0, 1, 0, 0]
    vs_vcb[2] = [0, 0, 1, 0]
    vs_vcb[3] = [0, 0, 0, 1]
    eng_v = str(mat.get("EngineVersion", "")) if mat else ""
    dcl_s4 = re.findall(r"dcl_resource_structured\s+(t\d+)\s*,\s*4\b", vs_asm)
    dcl_s16 = re.findall(r"dcl_resource_structured\s+(t\d+)\s*,\s*16\b", vs_asm)
    if dcl_s4 and dcl_s16 and ("UE5_" in eng_v or "l(37)" in vs_asm or "l(41)" in vs_asm or "l(44)" in vs_asm):
        op_v = env["obj_pos"]
        os_v = env["obj_scale"]
        # Identify PrimitiveSceneData vs InstanceSceneData slots dynamically across UE 5.0 / 5.1 / 5.7 layouts
        prim_counts = {}
        va_lines = vs_asm.splitlines()
        for li_p, ln_p in enumerate(va_lines):
            m_p = re.search(r"\b(i(?:mul|mad))\b[^\n]*\bl\((?:37|41|44)\)", ln_p)
            if not m_p:
                continue
            parts_p = m_p.group(0).split(",")
            dst_tok = (parts_p[1] if m_p.group(1) == "imul" else parts_p[0]).strip().split()[-1]
            dst_b, dst_m = split_reg_swizzle(dst_tok)
            refs = {f"{dst_b}.{lc}" for lc in (dst_m or "x")}
            for ln_n in va_lines[li_p + 1 : li_p + 8]:
                m_ld = re.search(r"ld_structured_indexable[^\n]*,\s*(r\d+\.[xyzw]+)\s*,\s*l\(\d+\)\s*,\s*(t\d+)\.", ln_n)
                if m_ld and m_ld.group(1) in refs:
                    tn = m_ld.group(2)
                    prim_counts[tn] = prim_counts.get(tn, 0) + 1
                    break
        prim_reg = max(prim_counts, key=prim_counts.get) if prim_counts else dcl_s16[0]
        m_inst_pg = re.search(r"imad\b[^\n]*\b(cb\d+)\[(\d+)\]\.z[^\n]*\n(?:[^\n]*\n){0,2}?[^\n]*ld_structured_indexable[^\n]*,\s*(t\d+)\.", vs_asm)
        if m_inst_pg and m_inst_pg.group(3) in dcl_s16 and m_inst_pg.group(3) != prim_reg:
            inst_reg = m_inst_pg.group(3)
        else:
            inst_reg = next((r for r in dcl_s16 if r != prim_reg), dcl_s16[1] if len(dcl_s16) > 1 else dcl_s16[0])
        id_reg = dcl_s4[0]
        vs_sb = dict(vs_env.get("struct_buffers") or {})
        vs_sb.setdefault(id_reg, {0: [RawU32(0), RawU32(0), RawU32(0), RawU32(0)]})
        if "0xf8800000" in vs_asm:
            # UE 5.1+ compressed FInstanceSceneData: identity rotation + quantized scale + translation
            max_sc = max(abs(os_v[0]), abs(os_v[1]), abs(os_v[2]), 1e-4)
            k_exp = math.ceil(math.log2(max_sc / 32767.0))
            step = 2.0 ** k_exp
            exp_bits = max(0, min(255, 127 + 15 + k_exp))
            qs = [max(0, min(65535, 32768 + int(round(os_v[c] / step)))) for c in range(3)]
            vs_sb.setdefault(inst_reg, {
                0: [RawU32(0), RawU32(0), RawU32(0), RawU32(0)],
                1: [RawU32(0x80008000), RawU32(0x80004000), RawU32((qs[1] << 16) | qs[0]), RawU32((exp_bits << 16) | qs[2])],
                2: [op_v[0], op_v[1], op_v[2], 0.0],
                3: [RawU32(0x80008000), RawU32(0x80004000), RawU32((qs[1] << 16) | qs[0]), RawU32((exp_bits << 16) | qs[2])],
                4: [op_v[0], op_v[1], op_v[2], 0.0],
            })
        else:
            vs_sb.setdefault(inst_reg, {
                0: [RawU32(0), RawU32(0), RawU32(0), RawU32(0)],
                1: [os_v[0], 0.0, 0.0, op_v[0]],
                2: [0.0, os_v[1], 0.0, op_v[1]],
                3: [0.0, 0.0, os_v[2], op_v[2]],
                4: [os_v[0], 0.0, 0.0, op_v[0]],
                5: [0.0, os_v[1], 0.0, op_v[1]],
                6: [0.0, 0.0, os_v[2], op_v[2]],
            })
        vs_env["struct_buffers"] = vs_sb
        soa_slots = {int(s) for s in re.findall(r"\b(?:iadd|ishl|imad)\b[^\n]*cb\d+\[(\d+)\]\.x", vs_asm) if int(s) >= 250}
        if not soa_slots:
            soa_slots = {272}
        for s_idx in soa_slots:
            vs_vcb[s_idx] = [RawU32(1), RawU32(0), RawU32(0), RawU32(0)]
        if "2097152.000000" in vs_asm:
            vs_vcb[60] = [0.0, 0.0, 0.0, 0.0]
            vs_vcb[64] = [0.0, 0.0, 0.0, 0.0]
            vs_vcb[125] = [0.0, 0.0, 0.0, 0.0]
            if "UE5_0" in eng_v:
                vs_vcb[72] = list(env["view_cb"][70])
            elif "UE5_1" in eng_v or "UE5_2" in eng_v:
                vs_vcb[76] = list(env["view_cb"][70])
            elif "UE5_7" in eng_v or "UE5_8" in eng_v:
                vs_vcb[128] = [0.0, 0.0, 0.0, 0.0]
    vs_env["view_cb"] = vs_vcb
    vs_vm = DxbcVM(mat, vs_sig, vs_insts, is_vs=True, icb_rows=vs_icb)
    # Pre-UE 4.18 (GAME_UE4_17 / 1.10) PassCB carries TranslatedWorldToClip in cb0[k..k+3] and ClampToNearPlane in cb0[k+4]
    if vs_vm.view_cb != "cb0" and vs_vm.mat_cb != "cb0":
        m_tw2c = re.search(
            r"mul r\d+\.xyzw, r\d+\.yyyy, cb0\[(\d+)\]\.xyzw\s+"
            r"mad r\d+\.xyzw, r\d+\.xxxx, cb0\[(\d+)\]\.xyzw[^\n]*\s+"
            r"mad r\d+\.xyzw, r\d+\.zzzz, cb0\[(\d+)\]\.xyzw[^\n]*\s+"
            r"(?:mov [^\n]+\s+)?add r\d+\.xyzw, r\d+\.xyzw, cb0\[(\d+)\]\.xyzw",
            vs_asm,
        )
        if m_tw2c:
            k0 = int(m_tw2c.group(2))
            if int(m_tw2c.group(1)) == k0 + 1 and int(m_tw2c.group(3)) == k0 + 2 and int(m_tw2c.group(4)) == k0 + 3:
                ec = dict(vs_env.get("extra_cbs") or {})
                cb0m = dict(ec.get("cb0") or {}) if isinstance(ec.get("cb0"), dict) else {}
                cb0m[k0] = [1.0, 0.0, 0.0, 0.0]
                cb0m[k0 + 1] = [0.0, 1.0, 0.0, 0.0]
                cb0m[k0 + 2] = [0.0, 0.0, 1.0, 0.0]
                cb0m[k0 + 3] = [0.0, 0.0, 0.0, 1.0]
                cb0m[k0 + 4] = [0.0, 0.0, 0.0, 0.0]
                ec["cb0"] = cb0m
                vs_env["extra_cbs"] = ec
    for m_pg in re.finditer(r"ushr\b[^\n]*\b(cb\d+)\[(\d+)\]\.x", vs_asm):
        pg_cb, pg_idx = m_pg.group(1), int(m_pg.group(2))
        if re.search(rf"and\b[^\n]*\b{pg_cb}\[{pg_idx}\]\.y", vs_asm) and re.search(rf"imad\b[^\n]*\b{pg_cb}\[{pg_idx}\]\.z", vs_asm):
            rows = list(vs_vm.mpc_cbs.get(pg_cb, []))
            while len(rows) <= pg_idx:
                rows.append([RawU32(0), RawU32(0), RawU32(0), RawU32(0)])
            rows[pg_idx] = [RawU32(0), RawU32(0), RawU32(1), RawU32(0)]
            vs_vm.mpc_cbs[pg_cb] = rows
    out = vs_vm.run(vs_env)
    sv = out.get(sv_reg, [0.0, 0.0, 0.0, 1.0])
    if sv[:3] == [0.0, 0.0, 0.0]:
        return None
    if ("UE5_7" in eng_v or "UE5_8" in eng_v) and dcl_s4 and dcl_s16:
        # Stale exports lacking 89->70 remap add 0 instead of PreViewTranslation; remapped exports output true TranslatedWorldPos.
        if not re.search(r"\bcb0\[70\]", vs_asm):
            return [sv[i] - env["wpos"][i] for i in range(3)]
    pre_view = env["view_cb"][70]
    twpos = [env["wpos"][i] + pre_view[i] for i in range(3)]
    return [sv[i] - twpos[i] for i in range(3)]


def _rel_diff(a: float, b: float) -> float:
    return abs(a - b) / max(1.0, abs(a), abs(b))


def verify_cpp_dir_detail(d: str, verbose: bool = True) -> Tuple[float, str]:
    import subprocess, tempfile
    asm_path = os.path.join(d, "pixel_shader.asm")
    mat_path = os.path.join(d, "material.json")
    if not os.path.exists(asm_path) or not os.path.exists(mat_path):
        return -1.0, ""
    mat = json.load(open(mat_path))
    lines = open(asm_path).read().splitlines()
    input_sig, insts, icb_rows = parse_asm(lines, return_icb=True)
    vm = DxbcVM(mat, input_sig, insts, icb_rows=icb_rows)
    exe = os.path.join(os.path.dirname(__file__), "headless_ue5", "verify_translator.exe")
    with tempfile.NamedTemporaryFile(suffix=".json", delete=False) as tf:
        tmp_json = tf.name
    try:
        subprocess.run([exe, d, "--dump-json", tmp_json], capture_output=True)
        if not os.path.exists(tmp_json) or os.path.getsize(tmp_json) == 0:
            return 999.0, "translator returned empty graph"
        graph = json.load(open(tmp_json))
    finally:
        if os.path.exists(tmp_json):
            os.remove(tmp_json)

    max_err = 0.0
    worst_detail = ""
    bm = str(mat.get("BlendMode", ""))
    sm = str(mat.get("ShadingModel", ""))
    dom = str(mat.get("MaterialDomain", ""))
    is_ui = "MD_UI" in dom or "MD_PostProcess" in dom or "MD_LightFunction" in dom
    is_translucent = ("Translucent" in bm or "Additive" in bm or "AlphaComposite" in bm or "Modulate" in bm) and not is_ui
    is_unlit = ("Unlit" in sm) or is_ui
    is_masked = "Masked" in bm
    props = graph.get("Props", {})
    has_bc = _find_prop(props, "BaseColor") is not None
    is_gbuffer = (has_bc or "o3" in "\n".join(lines)) and not is_translucent and not is_unlit
    clip_val = float(graph.get("OpacityMaskClipValue", mat.get("OpacityMaskClipValue", 0.3333)))

    def _rec(tag: str, a_val: float, b_val: float, idx_s: int):
        nonlocal max_err, worst_detail
        e = _rel_diff(a_val, b_val)
        if e > max_err:
            max_err = e
            worst_detail = f"{tag}@s{idx_s}: DXBC={a_val:.4f} CPP={b_val:.4f}"

    for idx, env in enumerate(make_test_envs(mat, input_sig)):
        out = vm.run(env)
        o0 = out.get("o0", [0, 0, 0, 0])
        dx_disc = out.get("_discarded", [0.0])[0] > 0.5
        if is_unlit:
            em_key = "EmissiveColor" if _find_prop(props, "EmissiveColor") else "BaseColor"
            cpp_o0 = eval_cpp_graph(graph, mat, env, em_key)
            if "Additive" in bm and _find_prop(props, "Opacity"):
                op_a = eval_cpp_graph(graph, mat, env, "Opacity")[0]
                cpp_o0 = [cpp_o0[c] * op_a for c in range(3)]
            for c in range(3):
                _rec(f"Emissive[{c}]", o0[c], cpp_o0[c], idx)
            if ("Translucent" in bm or "AlphaComposite" in bm) and _find_prop(props, "Opacity"):
                _rec("Opacity", o0[3], eval_cpp_graph(graph, mat, env, "Opacity")[0], idx)
        elif is_translucent:
            cpp_o0 = eval_cpp_graph(graph, mat, env, "EmissiveColor")
            if "Additive" in bm and _find_prop(props, "Opacity"):
                op_a = eval_cpp_graph(graph, mat, env, "Opacity")[0]
                cpp_o0 = [cpp_o0[c] * op_a for c in range(3)]
            for c in range(3):
                _rec(f"Emissive[{c}]", o0[c], cpp_o0[c], idx)
            if _find_prop(props, "Opacity"):
                _rec("Opacity", o0[3], eval_cpp_graph(graph, mat, env, "Opacity")[0], idx)
        else:
            cpp_o0 = eval_cpp_graph(graph, mat, env, "EmissiveColor")
            for c in range(3):
                _rec(f"Emissive[{c}]", o0[c], cpp_o0[c], idx)
            if is_gbuffer:
                if "o3" in out:
                    cpp_bc = eval_cpp_graph(graph, mat, env, "BaseColor") if has_bc else [0.0, 0.0, 0.0, 0.0]
                    for c in range(3):
                        _rec(f"BaseColor[{c}]", out["o3"][c], cpp_bc[c], idx)
                if "o2" in out:
                    if _find_prop(props, "Metallic"):
                        _rec("Metallic", out["o2"][0], eval_cpp_graph(graph, mat, env, "Metallic")[0], idx)
                    if _find_prop(props, "Specular"):
                        _rec("Specular", out["o2"][1], eval_cpp_graph(graph, mat, env, "Specular")[0], idx)
                    if _find_prop(props, "Roughness"):
                        _rec("Roughness", out["o2"][2], eval_cpp_graph(graph, mat, env, "Roughness")[0], idx)
                    if "FromMaterialExpression" in sm:
                        dx_sm = round(out["o2"][3] * 255.0) - 32
                        if _find_prop(props, "ShadingModel"):
                            cpp_sm = round(eval_cpp_graph(graph, mat, env, "ShadingModel")[0])
                            _rec("ShadingModel", float(dx_sm), float(cpp_sm), idx)
                        elif dx_sm != 1:
                            cpp_sm = float(graph.get("ShadingModel", 1))
                            _rec("ShadingModel", float(dx_sm), cpp_sm, idx)
                if "o1" in out and _find_prop(props, "Normal"):
                    dx_n = [out["o1"][c] * 2.0 - 1.0 for c in range(3)]
                    cpp_n_raw = eval_cpp_graph(graph, mat, env, "Normal")[:3]
                    nlen = math.sqrt(sum(x * x for x in cpp_n_raw))
                    cpp_n = [x / nlen for x in cpp_n_raw] if nlen > 1e-6 else [0.0, 0.0, 1.0]
                    for c in range(3):
                        _rec(f"Normal[{c}]", dx_n[c], cpp_n[c], idx)
        if is_masked and _find_prop(props, "OpacityMask"):
            cpp_clip = eval_cpp_graph(graph, mat, env, "OpacityMask")[0] < clip_val
            if dx_disc != cpp_clip:
                _rec("OpacityMaskClip", 1.0 if dx_disc else 0.0, 1.0 if cpp_clip else 0.0, idx)
        dx_wpo = eval_vs_wpo(mat, env)
        if dx_wpo is not None and any(abs(v) > 1e-3 for v in dx_wpo):
            if _find_prop(props, "WorldPositionOffset") is None:
                for c in range(3):
                    _rec(f"WPO[{c}]", dx_wpo[c], 0.0, idx)
            else:
                cpp_wpo = eval_cpp_graph(graph, mat, env, "WorldPositionOffset")
                for c in range(3):
                    _rec(f"WPO[{c}]", dx_wpo[c], cpp_wpo[c], idx)
        if verbose:
            status = "OK" if max_err < 1e-3 else f"DIFF"
            print(f"Sample {idx} [{status}]: o0=({o0[0]:.4f}, {o0[1]:.4f}, {o0[2]:.4f}) Emissive=({cpp_o0[0]:.4f}, {cpp_o0[1]:.4f}, {cpp_o0[2]:.4f})")
    if verbose:
        print(f"Max Multi-Output Error (REAL C++): {max_err:.6f} {worst_detail}")
    return max_err, worst_detail


def verify_cpp_dir(d: str, verbose: bool = True) -> float:
    return verify_cpp_dir_detail(d, verbose)[0]


def find_first_divergence(d: str) -> Optional[Tuple[int, str, str, str]]:
    asm_path = os.path.join(d, "pixel_shader.asm")
    mat_path = os.path.join(d, "material.json")
    if not os.path.exists(asm_path) or not os.path.exists(mat_path):
        return None
    mat = json.load(open(mat_path))
    lines = open(asm_path).read().splitlines()
    sig, insts, icb_rows = parse_asm(lines, return_icb=True)
    env = make_test_envs(mat, sig)[0]
    for k in range(1, len(insts) + 1):
        sub = insts[:k]
        op, sat, args, raw = sub[-1]
        if op in ("if_nz", "else", "endif", "dcl_globalFlags", "imad", "imul", "ld_structured_indexable", "ge", "lt", "eq", "ne", "ult", "ine", "ieq", "ret", "discard_nz", "discard_z"):
            continue
        if not args or args[0] == "null":
            continue
        dst_base, dst_mask = split_reg_swizzle(args[0])
        dx_r = DxbcVM(mat, sig, sub, icb_rows=icb_rows).run(env).get(dst_base, [0.0]*4)
        sr = TranslatorSim(mat, sig, sub).build()
        snode = sr.get(args[0]) or sr.get(dst_base)
        if snode is None and len(dst_mask) > 1:
            snode = sr.get(f"{dst_base}.{dst_mask}")
        if snode is None or snode.is_bp:
            continue
        sv = eval_node(snode, env, {})
        lanes = [SWIZ_MAP[c] for c in (dst_mask or "xyzw")]
        for li, lane in enumerate(lanes):
            s_val = sv[li] if dst_mask else sv[lane]
            if abs(dx_r[lane] - s_val) > 1e-2:
                return (k - 1, op, raw, f"DXBC={dx_r[lane]:.4f} SIM={s_val:.4f}")
    return None


def verify_dir(d: str, verbose: bool = True) -> float:
    asm_path = os.path.join(d, "pixel_shader.asm")
    mat_path = os.path.join(d, "material.json")
    if not os.path.exists(asm_path) or not os.path.exists(mat_path):
        return -1.0
    mat = json.load(open(mat_path))
    lines = open(asm_path).read().splitlines()
    input_sig, insts, icb_rows = parse_asm(lines, return_icb=True)
    vm = DxbcVM(mat, input_sig, insts, icb_rows=icb_rows)
    sim = TranslatorSim(mat, input_sig, insts)
    t_regs = sim.build()
    o0_node = t_regs.get("o0.xyz") or t_regs.get("o0")

    max_err = 0.0
    for idx, env in enumerate(make_test_envs(mat, input_sig)):
        out = vm.run(env)
        o0 = out.get("o0", [0, 0, 0, 0])
        memo = {}
        sim_o0 = eval_node(o0_node, env, memo) if o0_node else [0, 0, 0, 0]
        err = max(abs(o0[c] - sim_o0[c]) for c in range(3))
        max_err = max(max_err, err)
        if verbose:
            status = "OK" if err < 1e-3 else f"DIFF={err:.4f}"
            print(f"Sample {idx} [{status}]: DXBC=({o0[0]:.4f}, {o0[1]:.4f}, {o0[2]:.4f}) SIM=({sim_o0[0]:.4f}, {sim_o0[1]:.4f}, {sim_o0[2]:.4f})")
    if verbose:
        print(f"Max Emissive Error: {max_err:.6f}")
    return max_err


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Usage: python tools/verify_material.py [--cpp] [--all] <dir>")
        sys.exit(1)
    args_cli = sys.argv[1:]
    use_cpp = False
    if "--cpp" in args_cli:
        use_cpp = True
        args_cli.remove("--cpp")
    if args_cli[0] == "--all":
        root = args_cli[1]
        fails = []
        ok_cnt = 0
        for name in sorted(os.listdir(root)):
            sub = os.path.join(root, name)
            if os.path.isdir(sub):
                if use_cpp:
                    err, detail = verify_cpp_dir_detail(sub, verbose=False)
                else:
                    err, detail = verify_dir(sub, verbose=False), ""
                if err >= 0:
                    if err > 1e-3:
                        fails.append((name, err, detail))
                    else:
                        ok_cnt += 1
        print(f"Verified {ok_cnt + len(fails)} materials ({'REAL C++' if use_cpp else 'SIM'}): {ok_cnt} PASS, {len(fails)} DIFF")
        for name, err, detail in sorted(fails, key=lambda x: -x[1]):
            if use_cpp:
                print(f"  FAIL {name}: max_err={err:.4f} | {detail}")
            else:
                div = find_first_divergence(os.path.join(root, name))
                div_str = f" | first_div@{div[0]}: {div[2]} ({div[3]})" if div else ""
                print(f"  FAIL {name}: max_err={err:.4f}{div_str}")
    else:
        if use_cpp:
            verify_cpp_dir(args_cli[0], verbose=True)
        else:
            verify_dir(args_cli[0], verbose=True)
