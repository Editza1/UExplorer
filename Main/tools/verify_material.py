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
    sp = op.find(' ')
    if sp != -1:
        op = op[:sp]
    idx = op.find('.')
    if idx == -1:
        return op, ""
    return op[:idx], op[idx + 1:]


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


def parse_asm(lines: List[str]):
    input_sig = {}
    in_sig = False
    insts = []
    past_dcl = False

    for raw in lines:
        line = raw.strip()
        if not line:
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

        # Parse instruction
        m = re.match(r'^([a-zA-Z0-9_]+)(?:\(([^)]*)\))*\s*(.*)$', line)
        if not m:
            continue
        # Strip (...) modifiers like sample_b_indexable(texture2d)(float,...) or ld_structured_indexable(structured_buffer, stride=16)(...)
        depth_p = 0
        sp = -1
        for idx_c, ch_c in enumerate(line):
            if ch_c == '(':
                depth_p += 1
            elif ch_c == ')':
                depth_p -= 1
            elif ch_c == ' ' and depth_p == 0:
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

    return input_sig, insts


class DxbcVM:
    def __init__(self, mat: dict, input_sig: dict, insts: list, is_vs: bool = False):
        self.mat = mat
        self.input_sig = input_sig
        self.insts = insts
        self.is_vs = is_vs
        if is_vs:
            self.mat_cb = f"cb{mat.get('VsMaterialCbSlot', 2)}"
            self.view_cb = f"cb{mat.get('VsViewCbSlot', 0)}"
            mpc_slots = mat.get("VsMpcCbSlots", {})
            if not mpc_slots and mat.get("VsMpcCbSlot", -1) >= 0:
                mpc_slots = {f"cb{mat['VsMpcCbSlot']}": 0}
        else:
            self.mat_cb = f"cb{mat.get('PsMaterialCbSlot', 1)}"
            self.view_cb = f"cb{mat.get('PsViewCbSlot', 0)}"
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

    def run(self, env: dict) -> Dict[str, List[float]]:
        regs: Dict[str, List[float]] = {}

        def get_op(raw: str, dst_mask: str = "") -> List[float]:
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
                import struct
                vals = [float(int(x.strip(), 16)) if x.strip().startswith("0x") else struct.unpack("f", struct.pack("f", float(x.strip())))[0]
                        for x in raw[2:-1].split(",")]
                while len(vals) < 4:
                    vals.append(vals[-1] if vals else 0.0)
                vals = vals[:4]
            else:
                base, swiz = split_reg_swizzle(raw)
                if base.startswith("v"):
                    vec = env["inputs"].get(base, [0.0, 0.0, 0.0, 1.0])
                elif base.startswith(self.mat_cb + "["):
                    slot = int(base[len(self.mat_cb) + 1:-1])
                    vec = list(self.eval_cb[slot]) if slot < len(self.eval_cb) else [0.0, 0.0, 0.0, 0.0]
                elif base.startswith(self.view_cb + "["):
                    slot = int(base[len(self.view_cb) + 1:-1])
                    vec = list(env["view_cb"].get(slot, [0.0, 0.0, 0.0, 0.0]))
                elif any(base.startswith(k + "[") for k in self.mpc_cbs):
                    cb_k = base[:base.index("[")]
                    slot = int(base[len(cb_k) + 1:-1])
                    slots = self.mpc_cbs[cb_k]
                    vec = list(slots[slot]) if slot < len(slots) else [0.0, 0.0, 0.0, 0.0]
                elif base.startswith("cb1[") and self.mat_cb != "cb1":
                    slot = int(base[4:-1])
                    if slot in (3, 5, 18):
                        vec = list(env["obj_pos"]) + [1.0]
                    elif slot in (0, 1, 2):
                        vec = [0.0, 0.0, 0.0, 0.0]
                        vec[slot] = env["obj_scale"][slot]
                    elif slot in (6, 7, 8):
                        ax = slot - 6
                        vec = [0.0, 0.0, 0.0, 0.0]
                        vec[ax] = 1.0 / env["obj_scale"][ax]
                    elif slot in (24, 34):
                        vec = [0.25, 0.25, 0.25, 0.25]
                    else:
                        vec = [1.0, 1.0, 1.0, 1.0]
                elif base.startswith("cb2[") and self.mat_cb != "cb2":
                    vec = [1.0, 1.0, 1.0, 1.0]
                elif base.startswith("cb3[") and self.mat_cb != "cb3":
                    slot = int(base[4:-1])
                    vec = [0.25, 0.25, 0.25, 0.25] if slot == 24 else [1.0, 1.0, 1.0, 1.0]
                elif base.startswith("cb4[") and self.mat_cb != "cb4":
                    slot = int(base[4:-1])
                    vec = [0.25, 0.25, 0.25, 0.25] if slot == 24 else [1.0, 1.0, 1.0, 1.0]
                else:
                    vec = list(regs.get(base, [0.0, 0.0, 0.0, 0.0]))

                if not swiz:
                    vals = vec[:4]
                else:
                    vals = [vec[SWIZ_MAP[c]] for c in swiz]
                    while len(vals) < 4:
                        vals.append(vals[-1])

            if abs_v:
                vals = [abs(x) for x in vals]
            if neg:
                vals = [-x for x in vals]
            return vals

        def set_op(dst: str, vals: List[float], sat: bool = False):
            base, mask = split_reg_swizzle(dst)
            if base == "null":
                return
            if sat:
                vals = [min(1.0, max(0.0, x)) for x in vals]
            cur = list(regs.get(base, [0.0, 0.0, 0.0, 0.0]))
            if not mask:
                regs[base] = vals[:4]
            else:
                for ch in mask:
                    lane = SWIZ_MAP[ch]
                    cur[lane] = vals[lane] if lane < len(vals) else vals[0]
                regs[base] = cur

        # Precompute SV_Position & WorldPos / CameraVec consistency in env
        prim_offsets = {}
        skip_depth = 0
        else_depth = set()
        for op, sat, args, raw in self.insts:
            if op == "if_nz":
                skip_depth += 1
                continue
            elif op == "else":
                if skip_depth == 1:
                    else_depth.add(1)
                continue
            elif op == "endif":
                else_depth.discard(skip_depth)
                skip_depth = max(0, skip_depth - 1)
                continue
            if skip_depth > 0 and skip_depth not in else_depth:
                continue

            if op == "mov":
                set_op(args[0], get_op(args[1]), sat)
            elif op == "movc":
                c = get_op(args[0 + 1])
                a = get_op(args[2])
                b = get_op(args[3])
                set_op(args[0], [a[i] if c[i] != 0.0 else b[i] for i in range(4)], sat)
            elif op == "add":
                a, b = get_op(args[1]), get_op(args[2])
                set_op(args[0], [a[i] + b[i] for i in range(4)], sat)
            elif op == "mul":
                a, b = get_op(args[1]), get_op(args[2])
                set_op(args[0], [a[i] * b[i] for i in range(4)], sat)
            elif op == "mad":
                a, b, c = get_op(args[1]), get_op(args[2]), get_op(args[3])
                set_op(args[0], [a[i] * b[i] + c[i] for i in range(4)], sat)
            elif op == "div":
                a, b = get_op(args[1]), get_op(args[2])
                set_op(args[0], [a[i] / b[i] if abs(b[i]) > 1e-12 else 0.0 for i in range(4)], sat)
            elif op == "min":
                a, b = get_op(args[1]), get_op(args[2])
                set_op(args[0], [min(a[i], b[i]) for i in range(4)], sat)
            elif op == "max":
                a, b = get_op(args[1]), get_op(args[2])
                set_op(args[0], [max(a[i], b[i]) for i in range(4)], sat)
            elif op == "dp2":
                a, b = get_op(args[1]), get_op(args[2])
                d = a[0] * b[0] + a[1] * b[1]
                set_op(args[0], [d, d, d, d], sat)
            elif op == "dp3":
                a, b = get_op(args[1]), get_op(args[2])
                d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
                set_op(args[0], [d, d, d, d], sat)
            elif op == "dp4":
                a, b = get_op(args[1]), get_op(args[2])
                d = sum(a[i] * b[i] for i in range(4))
                set_op(args[0], [d, d, d, d], sat)
            elif op == "sqrt":
                a = get_op(args[1])
                set_op(args[0], [math.sqrt(max(0.0, x)) for x in a], sat)
            elif op == "rsq":
                a = get_op(args[1])
                set_op(args[0], [1.0 / math.sqrt(max(1e-12, x)) for x in a], sat)
            elif op == "frc":
                a = get_op(args[1])
                set_op(args[0], [x - math.floor(x) for x in a], sat)
            elif op == "round_pi":
                a = get_op(args[1])
                set_op(args[0], [float(math.ceil(x)) for x in a], sat)
            elif op == "round_ni":
                a = get_op(args[1])
                set_op(args[0], [float(math.floor(x)) for x in a], sat)
            elif op == "round_ne":
                a = get_op(args[1])
                set_op(args[0], [float(round(x)) for x in a], sat)
            elif op == "log":
                a = get_op(args[1])
                set_op(args[0], [math.log2(max(1e-12, x)) for x in a], sat)
            elif op == "exp":
                a = get_op(args[1])
                set_op(args[0], [math.pow(2.0, min(80.0, max(-80.0, x))) for x in a], sat)
            elif op == "sincos":
                a = get_op(args[2])
                if args[0] != "null":
                    set_op(args[0], [math.sin(x) for x in a], sat)
                if args[1] != "null":
                    set_op(args[1], [math.cos(x) for x in a], sat)
            elif op == "ge":
                a, b = get_op(args[1]), get_op(args[2])
                set_op(args[0], [1.0 if a[i] >= b[i] else 0.0 for i in range(4)], False)
            elif op == "lt":
                a, b = get_op(args[1]), get_op(args[2])
                set_op(args[0], [1.0 if a[i] < b[i] else 0.0 for i in range(4)], False)
            elif op == "eq":
                a, b = get_op(args[1]), get_op(args[2])
                set_op(args[0], [1.0 if a[i] == b[i] else 0.0 for i in range(4)], False)
            elif op == "ne":
                a, b = get_op(args[1]), get_op(args[2])
                set_op(args[0], [1.0 if a[i] != b[i] else 0.0 for i in range(4)], False)
            elif op == "and":
                a, b = get_op(args[1]), get_op(args[2])
                out = []
                for i in range(4):
                    if a[i] in (0.0, 1.0) and b[i] not in (0.0, 1.0):
                        out.append(b[i] if a[i] != 0.0 else 0.0)
                    elif b[i] in (0.0, 1.0) and a[i] not in (0.0, 1.0):
                        out.append(a[i] if b[i] != 0.0 else 0.0)
                    else:
                        out.append(1.0 if (a[i] != 0.0 and b[i] != 0.0) else 0.0)
                set_op(args[0], out, False)
            elif op == "or":
                a, b = get_op(args[1]), get_op(args[2])
                set_op(args[0], [1.0 if (a[i] != 0.0 or b[i] != 0.0) else 0.0 for i in range(4)], False)
            elif op in ("imul", "imad"):
                # Track primitive buffer offset for ObjectPosition / ObjectScale
                if op == "imul":
                    base_r, mask_r = split_reg_swizzle(args[1])
                    for lc in (mask_r or "xyzw"):
                        prim_offsets[f"{base_r}.{lc}"] = 0
                elif op == "imad" and len(args) >= 4 and args[3].startswith("l(") and args[3].endswith(")"):
                    vals = [int(float(x.strip())) for x in args[3][2:-1].split(",")]
                    base_r, mask_r = split_reg_swizzle(args[0])
                    if len(vals) == 4 and mask_r and mask_r != "xyzw":
                        for lc in mask_r:
                            prim_offsets[f"{base_r}.{lc}"] = vals[SWIZ_MAP[lc]]
                    else:
                        for idx, lc in enumerate(mask_r or "xyzw"):
                            if idx < len(vals):
                                prim_offsets[f"{base_r}.{lc}"] = vals[idx]
            elif op == "ld_structured_indexable":
                # t0 primitive struct: offset 5/18 = ObjectPosition, 0..2 = LocalToWorld, 6..8 = WorldToLocal
                off_val = prim_offsets.get(args[1], 0)
                byte_off = 0
                if len(args) >= 3 and args[2].startswith("l(") and args[2].endswith(")"):
                    byte_off = int(float(args[2][2:-1])) // 4
                base_r, mask_r = split_reg_swizzle(args[0])
                for lc in (mask_r or "xyzw"):
                    prim_offsets.pop(f"{base_r}.{lc}", None)
                if off_val in (3, 5, 18):
                    vec = env["obj_pos"] + [1.0]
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
                else:
                    vec = [0.0, 0.0, 0.0, 0.0]
                if byte_off > 0 and byte_off < 4:
                    vec = vec[byte_off:] + vec[:byte_off]
                _, t_swiz = split_reg_swizzle(args[3]) if len(args) >= 4 else ("", "")
                if t_swiz:
                    vec = [vec[SWIZ_MAP[c]] for c in t_swiz]
                    while len(vec) < 4:
                        vec.append(vec[-1])
                set_op(args[0], vec)
            elif op == "ld_indexable":
                # VS VertexFactory buffers: detect TangentBasis (.wxyz or 2+ loads), TexCoords (<), VertexColor (>)
                t_base, t_swiz = split_reg_swizzle(args[2]) if len(args) >= 3 else ("t1", "")
                if not hasattr(self, "_tb_slot"):
                    self._tb_slot = 2
                    for item in self.insts:
                        i_op, i_args = item[0], item[2]
                        if i_op == "ld_indexable" and len(i_args) >= 3:
                            tb, ts = split_reg_swizzle(i_args[2])
                            if ts == "wxyz" and tb.startswith("t") and tb[1:].isdigit():
                                self._tb_slot = int(tb[1:])
                                break
                t_num = int(t_base[1:]) if t_base.startswith("t") and t_base[1:].isdigit() else 1
                if t_num == self._tb_slot:
                    vec = [1.0, 0.0, 0.0, 0.0] if t_swiz == "wxyz" else [0.0, 0.0, 1.0, 1.0]
                elif t_num > self._tb_slot:
                    vec = list(env["vcol"])
                else:
                    vec = [env["uv0"][0], env["uv0"][1], env["uv0"][0] * 0.5, env["uv0"][1] * 0.5]
                if t_swiz:
                    vec = [vec[SWIZ_MAP[c]] for c in t_swiz]
                    while len(vec) < 4:
                        vec.append(vec[-1])
                set_op(args[0], vec)
            elif op.startswith("sample"):
                if "(texture3d)" in raw:
                    set_op(args[0], [0.0, 0.0, 0.0, 1.0], sat)
                    continue
                uv = get_op(args[1])
                t_base, t_swiz = split_reg_swizzle(args[2])
                tex_val = env["sample_fn"](t_base, uv[0], uv[1])
                if t_swiz:
                    swizzled = [tex_val[SWIZ_MAP[c]] for c in t_swiz]
                    while len(swizzled) < 4:
                        swizzled.append(swizzled[-1])
                    tex_val = swizzled
                set_op(args[0], tex_val, sat)
        return regs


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
        vcol = [0.15 * k if k < 4 else 0.0, 0.0, 0.0, 1.0]
        time_val = 1.37 + 0.4 * k

        tex_slots_map = mat.get("PsTextureSlots", {}) if mat else {}

        def sample_fn(t_base, su, sv, kk=k):
            t_key = tex_slots_map.get(t_base, t_base)
            t_id = sum((idx + 1) * ord(ch) for idx, ch in enumerate(t_key)) * 0.37
            r = 0.15 + 0.7 * ((math.sin(su * 12.3 + kk + t_id * 0.1) * 0.5 + 0.5))
            g = 0.15 + 0.7 * ((math.cos(sv * 9.7 + kk + t_id * 0.2) * 0.5 + 0.5))
            b = 0.15 + 0.7 * ((math.sin((su + sv) * 7.1 + t_id + kk * 1.3) * 0.5 + 0.5))
            a = 0.8
            return [r, g, b, a]

        twpos = [-cam[0] * 200.0, -cam[1] * 200.0, -cam[2] * 200.0]
        pre_view = [twpos[i] - wpos[i] for i in range(3)]

        inputs = {}
        if input_sig:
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
                elif sem == "COLOR" and idx == 1:
                    inputs[reg] = [1.0, 1.0, 1.0, 1.0]
                elif sem == "COLOR" and idx >= 2:
                    inputs[reg] = [1.0, 1.0, 1.0, 1.0]
                elif sem == "COLOR":
                    inputs[reg] = vcol
                elif sem == "TEXCOORD" and idx == 0:
                    vf = str(mat.get("PsVertexFactory", ""))
                    if "NiagaraSprite" in vf or "ParticleSprite" in vf:
                        inputs[reg] = [1.0, 1.0, 1.0, 1.0]
                    else:
                        inputs[reg] = [u, v, u * 0.5, v * 0.5]
                elif sem == "TEXCOORD" and idx == 1:
                    vf = str(mat.get("PsVertexFactory", ""))
                    if "NiagaraSprite" in vf or "ParticleSprite" in vf:
                        inputs[reg] = [u, v, 0.0, 0.0]
                    else:
                        inputs[reg] = [u * 0.5, v * 0.5, 0.0, 0.0]
                elif sem == "TEXCOORD" and idx == 2:
                    inputs[reg] = [u * 0.25, v * 0.25, 0.0, 0.0]
                elif sem == "TEXCOORD" and idx == 9:
                    inputs[reg] = [twpos[0], twpos[1], twpos[2], 1.0]
                elif sem == "TEXCOORD" and idx in (7, 8):
                    inputs[reg] = [0.0, 0.0, 0.0, 1.0]
                elif sem == "PARTICLE_SUBUVS":
                    inputs[reg] = [u, v, u * 0.5, v * 0.5]
                elif sem == "PARTICLE_DYNAMIC_PARAM":
                    inputs[reg] = [1.0, 1.0, 1.0, 1.0]
                elif sem == "TEXCOORD":
                    inputs[reg] = [u, v, 0.0, 0.0]
                elif sem == "SV_Position":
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
                12: [1, 0, 0, 0],
                13: [0, 1, 0, 0],
                14: [0, 0, 1, 0],
                16: [1, 0, 0, 0],
                17: [0, 1, 0, 0],
                18: [0, 0, 1, 0],
                24: [1, 0, 0, 0],
                25: [0, 1, 0, 0],
                26: [0, 0, 1, 0],
                31: [0, 0, 0, 1],
                44: [1, 0, 0, 0],
                45: [0, 1, 0, 0],
                46: [0, 0, 1, 0],
                47: [0, 0, 0, 1],
                65: [0, 0, 0, -0.005],
                67: [-pre_view[0], -pre_view[1], -pre_view[2], 0.0],
                70: pre_view + [0.0],
                129: [0.0, 0.0, 0.0, 0.0],
                130: [1920.0, 1080.0, 1.0 / 1920.0, 1.0 / 1080.0],
                135: [1.0, 1.0, 1.0, 1.0],
                136: [0.0, 0.0, 0.0, 0.0],
                137: [0.0, 0.0, 0.0, 0.0],
                138: [0.0, 0.0, 0.0, 1.0],
                139: [0.0, 1.0, 0.0, 0.0],
                140: [0.0, 0.0, 0.0, 0.0],
                141: [0.0, 0.0, 0.0, 1.0],
                142: [0.0, 0.0, time_val, 0.0],
                143: [0.0, 0.0, 0.0, 0.0],
                145: [0.0, 0.0, 0.0, 0.0],
                185: [1.0, 1.0, 1.0, 1.0],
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
                if sem == "SV_Position":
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


def eval_cpp_graph(graph: dict, mat: dict, env: dict, prop_key: str = "5") -> List[float]:
    nodes = {n["id"]: n for n in graph.get("Nodes", [])}
    props = graph.get("Props", {})
    if prop_key not in props:
        return [0.0, 0.0, 0.0, 0.0]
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
        if nid in memo:
            return slice_pin(memo[nid][0], memo[nid][1], pin)
        n = nodes[nid]
        c = n["cls"]
        ch = 1
        res = [0.0, 0.0, 0.0, 0.0]
        if c == "UMaterialExpressionConstant":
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
            if uv == 0: res = [env["uv0"][0], env["uv0"][1], 0.0, 0.0]
            elif uv in (1, 2): res = [env["uv2"][0], env["uv2"][1], 0.0, 0.0]
            else: res = [env["uv4"][0], env["uv4"][1], 0.0, 0.0]
            ch = 2
        elif c == "UMaterialExpressionVertexColor":
            res = list(env["vcol"]); ch = 3
        elif c == "UMaterialExpressionParticleColor":
            res = [1.0, 1.0, 1.0, 1.0]; ch = 4
        elif c == "UMaterialExpressionDynamicParameter":
            res = [1.0, 1.0, 1.0, 1.0]; ch = 4
        elif c == "UMaterialExpressionCameraPositionWS":
            res = [env["wpos"][0] + env["cam"][0]*200.0, env["wpos"][1] + env["cam"][1]*200.0, env["wpos"][2] + env["cam"][2]*200.0, 1.0]; ch = 3
        elif c == "UMaterialExpressionScreenPosition":
            # Default ViewportUV; PixelPosition pin handled in get_in
            res = [(-env["cam"][0]*200.0) / 1920.0, (-env["cam"][1]*200.0) / 1080.0, 0.0, 0.0]; ch = 2
        elif c == "UMaterialExpressionPixelDepth":
            res = [200.0, 200.0, 200.0, 200.0]; ch = 1
        elif c == "UMaterialExpressionDepthFade":
            res = [0.0, 0.0, 0.0, 0.0]; ch = 1
        elif c == "UMaterialExpressionTransform":
            v, ch = get_in(n, "", 0.0)
            st, dt = n.get("st", 1), n.get("dt", 2)
            if st == 1 and dt == 2:
                res = [v[i] * env["obj_scale"][i] if i < 3 else v[i] for i in range(4)]
            elif st == 2 and dt == 1:
                res = [v[i] / env["obj_scale"][i] if i < 3 else v[i] for i in range(4)]
            else:
                res = list(v)
        elif c == "UMaterialExpressionVertexNormalWS":
            res = [0.0, 0.0, 1.0, 1.0]; ch = 3
        elif c == "UMaterialExpressionVertexTangentWS":
            res = [1.0, 0.0, 0.0, 0.0]; ch = 3
        elif c == "UMaterialExpressionCameraVectorWS":
            res = list(env["cam"]) + [0.0]; ch = 3
        elif c == "UMaterialExpressionWorldPosition":
            res = list(env["wpos"]) + [0.0]; ch = 3
        elif c == "UMaterialExpressionObjectPositionWS":
            res = list(env["obj_pos"]) + [0.0]; ch = 3
        elif c == "UMaterialExpressionObjectRadius":
            res = [1.0, 1.0, 1.0, 1.0]; ch = 1
        elif c == "UMaterialExpressionTime":
            res = [env["time"]]*4; ch = 1
        elif c == "UMaterialExpressionTwoSidedSign":
            res = [1.0]*4; ch = 1
        elif c == "UMaterialExpressionTextureSampleParameter2D":
            uv_v, _ = get_in(n, "UVs", 0.0)
            if not any(l["dst"].lower() == "uvs" for l in n.get("in", [])):
                uv_v = [env["uv0"][0], env["uv0"][1], 0.0, 0.0]
            tb = param_to_t.get(n.get("name", ""), "") or name_to_t.get(n["tex"], "t1")
            t = env["sample_fn"](tb, uv_v[0], uv_v[1])
            if n.get("stype") == 3: # SAMPLERTYPE_Normal unpacks [0,1] -> [-1,1]
                t = [t[0]*2.0-1.0, t[1]*2.0-1.0, t[2]*2.0-1.0, t[3]]
            res = t; ch = 3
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
        elif c == "UMaterialExpressionPower":
            a, ca = get_in(n, "Base", 0.0); b, cb = get_in(n, "Exp", n["ce"])
            ch = max(ca, cb); res = [0.0 if a[i] <= 0.0 else math.pow(a[i], b[i]) for i in range(4)]
        elif c == "UMaterialExpressionLinearInterpolate":
            a, ca = get_in(n, "A", n["ca"]); b, cb = get_in(n, "B", n["cb"]); al, _ = get_in(n, "Alpha", n["cal"])
            ch = max(ca, cb); res = [a[i] + (b[i] - a[i]) * al[i] for i in range(4)]
        elif c == "UMaterialExpressionDotProduct":
            a, ca = get_in(n, "A", 0.0); b, cb = get_in(n, "B", 0.0)
            lanes = max(ca, cb); d = sum(a[i]*b[i] for i in range(lanes))
            res = [d]*4; ch = 1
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
        elif c == "UMaterialExpressionSquareRoot":
            a, ch = get_in(n, "", 0.0); res = [math.sqrt(max(0.0, a[i])) for i in range(4)]
        elif c == "UMaterialExpressionLogarithm2":
            a, ch = get_in(n, "", 1.0); res = [math.log2(max(1e-12, a[i])) for i in range(4)]
        elif c == "UMaterialExpressionSine":
            a, ch = get_in(n, "", 0.0); k = 1.0 if abs(n["per"] - 2.0 * math.pi) < 1e-5 else (2.0 * math.pi) / max(1e-6, n["per"])
            res = [math.sin(a[i] * k) for i in range(4)]
        elif c == "UMaterialExpressionCosine":
            a, ch = get_in(n, "", 0.0); k = 1.0 if abs(n["per"] - 2.0 * math.pi) < 1e-5 else (2.0 * math.pi) / max(1e-6, n["per"])
            res = [math.cos(a[i] * k) for i in range(4)]
        elif c == "UMaterialExpressionIf":
            a, _ = get_in(n, "A", 0.0); b, _ = get_in(n, "B", n["cb"])
            gt, ct = get_in(n, "AGreaterThanB", 0.0)
            eq, _ = get_in(n, "AEqualsB", 0.0) if any(l["dst"].lower() == "aequalsb" for l in n.get("in", [])) else (gt, ct)
            lt, cl = get_in(n, "ALessThanB", 0.0)
            ch = max(ct, cl)
            res = gt if a[0] > b[0] else lt if a[0] < b[0] else eq
        memo[nid] = (res, ch)
        return slice_pin(res, ch, pin)

    return eval_n(props[prop_key]["id"], props[prop_key]["pin"])[0]


def eval_vs_wpo(mat: dict, env: dict) -> Optional[List[float]]:
    vs_asm = mat.get("VertexShaderAsm", "")
    if not vs_asm:
        return None
    vs_lines = vs_asm.splitlines()
    vs_sig, vs_insts = parse_asm(vs_lines)
    sv_reg = "o5"
    for ln in vs_lines:
        s = ln.strip()
        if s.startswith("dcl_output_siv") and "position" in s:
            sv_reg = s.split()[1].split(".")[0].split(",")[0]
            break
    vs_env = dict(env)
    vs_inputs = dict(env["inputs"])
    local_pos = [(env["wpos"][i] - env["obj_pos"][i]) / env["obj_scale"][i] for i in range(3)] + [1.0]
    vs_inputs["v0"] = local_pos
    vs_inputs["v1"] = [0.0, 0.0, 0.0, 0.0]
    vs_inputs["v2"] = [0.0, 0.0, 0.0, 0.0]
    vs_env["inputs"] = vs_inputs
    vs_vcb = dict(env["view_cb"])
    vs_vcb[0] = [1, 0, 0, 0]
    vs_vcb[1] = [0, 1, 0, 0]
    vs_vcb[2] = [0, 0, 1, 0]
    vs_vcb[3] = [0, 0, 0, 1]
    vs_env["view_cb"] = vs_vcb
    out = DxbcVM(mat, vs_sig, vs_insts, is_vs=True).run(vs_env)
    sv = out.get(sv_reg, [0.0, 0.0, 0.0, 1.0])
    if sv[:3] == [0.0, 0.0, 0.0]:
        return None
    pre_view = env["view_cb"][70]
    twpos = [env["wpos"][i] + pre_view[i] for i in range(3)]
    return [sv[i] - twpos[i] for i in range(3)]


def _rel_diff(a: float, b: float) -> float:
    return abs(a - b) / max(1.0, abs(a), abs(b))


def verify_cpp_dir(d: str, verbose: bool = True) -> float:
    import subprocess, tempfile
    asm_path = os.path.join(d, "pixel_shader.asm")
    mat_path = os.path.join(d, "material.json")
    if not os.path.exists(asm_path) or not os.path.exists(mat_path):
        return -1.0
    mat = json.load(open(mat_path))
    lines = open(asm_path).read().splitlines()
    input_sig, insts = parse_asm(lines)
    vm = DxbcVM(mat, input_sig, insts)
    exe = os.path.join(os.path.dirname(__file__), "headless_ue5", "verify_translator.exe")
    with tempfile.NamedTemporaryFile(suffix=".json", delete=False) as tf:
        tmp_json = tf.name
    try:
        subprocess.run([exe, d, "--dump-json", tmp_json], capture_output=True)
        if not os.path.exists(tmp_json) or os.path.getsize(tmp_json) == 0:
            return 999.0
        graph = json.load(open(tmp_json))
    finally:
        if os.path.exists(tmp_json):
            os.remove(tmp_json)

    max_err = 0.0
    is_translucent = "Translucent" in str(mat.get("BlendMode", "")) or "Additive" in str(mat.get("BlendMode", ""))
    is_unlit = "Unlit" in str(mat.get("ShadingModel", ""))
    props = graph.get("Props", {})
    is_gbuffer = ("0" in props) and not is_translucent and not is_unlit
    for idx, env in enumerate(make_test_envs(mat, input_sig)):
        out = vm.run(env)
        o0 = out.get("o0", [0, 0, 0, 0])
        prop_key = "5" if "5" in props else ("0" if "0" in props else "5")
        cpp_o0 = eval_cpp_graph(graph, mat, env, prop_key)
        if "Additive" in str(mat.get("BlendMode", "")) and "6" in props:
            cpp_op_add = eval_cpp_graph(graph, mat, env, "6")[0]
            cpp_o0 = [cpp_o0[c] * cpp_op_add for c in range(3)]
        err = max(_rel_diff(o0[c], cpp_o0[c]) for c in range(3))
        if is_gbuffer:
            if "0" in props and "o3" in out:
                cpp_bc = eval_cpp_graph(graph, mat, env, "0")
                err = max(err, max(_rel_diff(out["o3"][c], cpp_bc[c]) for c in range(3)))
            if "1" in props and "o2" in out:
                cpp_met = eval_cpp_graph(graph, mat, env, "1")
                err = max(err, _rel_diff(out["o2"][0], cpp_met[0]))
            if "2" in props and "o2" in out:
                cpp_spec = eval_cpp_graph(graph, mat, env, "2")
                err = max(err, _rel_diff(out["o2"][1], cpp_spec[0]))
            if "3" in props and "o2" in out:
                cpp_rough = eval_cpp_graph(graph, mat, env, "3")
                err = max(err, _rel_diff(out["o2"][2], cpp_rough[0]))
            if "4" in props and "o1" in out:
                dx_n = [out["o1"][c] * 2.0 - 1.0 for c in range(3)]
                cpp_n_raw = eval_cpp_graph(graph, mat, env, "4")[:3]
                nlen = math.sqrt(sum(x * x for x in cpp_n_raw))
                cpp_n = [x / nlen for x in cpp_n_raw] if nlen > 1e-6 else [0.0, 0.0, 1.0]
                err = max(err, max(_rel_diff(dx_n[c], cpp_n[c]) for c in range(3)))
        if is_unlit and not "Additive" in str(mat.get("BlendMode", "")) and "0" in props:
            cpp_bc = eval_cpp_graph(graph, mat, env, "0")
            err = max(err, max(_rel_diff(o0[c], cpp_bc[c]) for c in range(3)))
        if is_translucent and not "Additive" in str(mat.get("BlendMode", "")) and "6" in props:
            cpp_op = eval_cpp_graph(graph, mat, env, "6")
            err = max(err, _rel_diff(o0[3], cpp_op[0]))
        if "8" in props:
            dx_wpo = eval_vs_wpo(mat, env)
            if dx_wpo is not None:
                cpp_wpo = eval_cpp_graph(graph, mat, env, "8")
                err = max(err, max(_rel_diff(dx_wpo[c], cpp_wpo[c]) for c in range(3)))
        max_err = max(max_err, err)
        if verbose:
            status = "OK" if err < 1e-3 else f"DIFF={err:.4f}"
            print(f"Sample {idx} [{status}]: DXBC=({o0[0]:.4f}, {o0[1]:.4f}, {o0[2]:.4f}) CPP=({cpp_o0[0]:.4f}, {cpp_o0[1]:.4f}, {cpp_o0[2]:.4f})")
    if verbose:
        print(f"Max Multi-Output Error (REAL C++): {max_err:.6f}")
    return max_err


def find_first_divergence(d: str) -> Optional[Tuple[int, str, str, str]]:
    asm_path = os.path.join(d, "pixel_shader.asm")
    mat_path = os.path.join(d, "material.json")
    if not os.path.exists(asm_path) or not os.path.exists(mat_path):
        return None
    mat = json.load(open(mat_path))
    lines = open(asm_path).read().splitlines()
    sig, insts = parse_asm(lines)
    env = make_test_envs(mat, sig)[0]
    for k in range(1, len(insts) + 1):
        sub = insts[:k]
        op, sat, args, raw = sub[-1]
        if op in ("if_nz", "else", "endif", "dcl_globalFlags", "imad", "imul", "ld_structured_indexable", "ge", "lt", "eq", "ne", "ult", "ine", "ieq", "ret", "discard_nz", "discard_z"):
            continue
        if not args or args[0] == "null":
            continue
        dst_base, dst_mask = split_reg_swizzle(args[0])
        dx_r = DxbcVM(mat, sig, sub).run(env).get(dst_base, [0.0]*4)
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
    input_sig, insts = parse_asm(lines)
    vm = DxbcVM(mat, input_sig, insts)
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
                err = verify_cpp_dir(sub, verbose=False) if use_cpp else verify_dir(sub, verbose=False)
                if err >= 0:
                    if err > 1e-3:
                        fails.append((name, err))
                    else:
                        ok_cnt += 1
        print(f"Verified {ok_cnt + len(fails)} materials ({'REAL C++' if use_cpp else 'SIM'}): {ok_cnt} PASS, {len(fails)} DIFF")
        for name, err in sorted(fails, key=lambda x: -x[1]):
            div = find_first_divergence(os.path.join(root, name))
            div_str = f" | first_div@{div[0]}: {div[2]} ({div[3]})" if div else ""
            print(f"  FAIL {name}: max_err={err:.4f}{div_str}")
    else:
        if use_cpp:
            verify_cpp_dir(args_cli[0], verbose=True)
        else:
            verify_dir(args_cli[0], verbose=True)
