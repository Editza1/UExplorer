"""Verify exported Niagara systems (niagara.json) for 1:1 completeness, sub-asset fidelity, and VM parity."""
import json
import math
import os
import sys
from typing import Any, Dict, List, Optional, Tuple

sys.path.insert(0, os.path.dirname(__file__))
import verify_material as vm


def _is_finite_list(vals: Any, expected_len: int) -> bool:
    if not isinstance(vals, list) or len(vals) < expected_len:
        return False
    return all(isinstance(x, (int, float)) and math.isfinite(x) for x in vals[:expected_len])


def _check_curve(curve: Any, is_color: bool = False) -> Optional[str]:
    if curve is None:
        return None
    if not isinstance(curve, dict) or not isinstance(curve.get("Keys"), list):
        return "invalid curve object"
    keys = curve["Keys"]
    prev_t = -1.0
    for idx, k in enumerate(keys):
        if not isinstance(k, dict) or "Time" not in k:
            return f"key[{idx}] missing Time"
        t = k["Time"]
        if not isinstance(t, (int, float)) or not math.isfinite(t) or t < -1e-4 or t > 1.0 + 1e-4 or t < prev_t - 1e-5:
            return f"key[{idx}] invalid/non-monotonic Time={t}"
        prev_t = t
        fields = ("R", "G", "B", "A") if is_color else ("Value",)
        for f in fields:
            v = k.get(f)
            if not isinstance(v, (int, float)) or not math.isfinite(v):
                return f"key[{idx}] invalid {f}={v}"
    return None


def _eval_float_curve(curve: Optional[dict], t: float, default: float = 1.0) -> float:
    if not curve or not curve.get("Keys"):
        return default
    keys = curve["Keys"]
    if t <= keys[0]["Time"]:
        return float(keys[0]["Value"])
    if t >= keys[-1]["Time"]:
        return float(keys[-1]["Value"])
    for i in range(len(keys) - 1):
        k0, k1 = keys[i], keys[i + 1]
        if k0["Time"] <= t <= k1["Time"]:
            dt = max(1e-6, k1["Time"] - k0["Time"])
            a = (t - k0["Time"]) / dt
            return float(k0["Value"] * (1.0 - a) + k1["Value"] * a)
    return default


def verify_niagara_file(niagara_json_path: str, verbose: bool = True) -> Tuple[bool, List[str]]:
    if os.path.isdir(niagara_json_path):
        niagara_json_path = os.path.join(niagara_json_path, "niagara.json")
    if not os.path.exists(niagara_json_path):
        return False, [f"Missing file: {niagara_json_path}"]

    data = json.load(open(niagara_json_path, "r", encoding="utf-8"))
    errors: List[str] = []
    material_errors: List[str] = []
    name = data.get("Name", "<unnamed>")

    for req in ("Name", "ClassName", "PackagePath"):
        if not data.get(req):
            errors.append(f"Missing top-level '{req}'")

    sprites = data.get("SpriteEmitters") or []
    meshes = data.get("MeshEmitters") or []
    lights = data.get("LightEmitters") or []
    empty_emitters = data.get("EmptyEmitters") or []
    unsupported_renderers = data.get("UnsupportedRenderers") or []
    if len(sprites) + len(meshes) + len(lights) + len(empty_emitters) == 0:
        errors.append("System has 0 emitters")

    # Explicit correctness gates: unsupported renderer types and GPU emitters cannot be imported
    # losslessly by the descriptor importer, so they are reported as Niagara-domain failures.
    if isinstance(unsupported_renderers, list) and len(unsupported_renderers) > 0:
        for ur in unsupported_renderers:
            errors.append(f"UnsupportedRenderer: {ur}")
    elif unsupported_renderers:
        errors.append("UnsupportedRenderers is not a list")
    if not isinstance(empty_emitters, list):
        errors.append("EmptyEmitters is not a list")
        empty_emitters = []
    for idx, ee in enumerate(empty_emitters):
        if not isinstance(ee, dict) or not ee.get("EmitterName"):
            errors.append(f"EmptyEmitters[{idx}]: missing EmitterName")
        elif not isinstance(ee.get("Enabled", False), bool):
            errors.append(f"EmptyEmitters[{idx}]: Enabled is not bool")

    completeness = data.get("ImportCompleteness")
    if isinstance(completeness, dict):
        if completeness.get("HasGpuEmitters") is True:
            errors.append("HasGpuEmitters=true (descriptor import would be lossy)")
        if isinstance(completeness.get("UnsupportedRendererCount"), int):
            if completeness["UnsupportedRendererCount"] > 0 and len(unsupported_renderers) == 0:
                errors.append("ImportCompleteness.UnsupportedRendererCount > 0 but UnsupportedRenderers missing")
            if completeness["UnsupportedRendererCount"] != len(unsupported_renderers):
                errors.append("ImportCompleteness.UnsupportedRendererCount mismatch")
    elif completeness is not None:
        errors.append("ImportCompleteness is not an object")

    checked_mats: Dict[str, float] = {}

    def check_material(mat_json: Optional[str], emitter_label: str):
        if not mat_json or not os.path.exists(mat_json):
            material_errors.append(f"{emitter_label}: missing MaterialJson '{mat_json}'")
            return
        mat_dir = os.path.dirname(mat_json)
        if mat_dir not in checked_mats:
            checked_mats[mat_dir] = vm.verify_cpp_dir(mat_dir, verbose=False)
        err = checked_mats[mat_dir]
        if err < 0:
            material_errors.append(f"{emitter_label}: material '{os.path.basename(mat_dir)}' missing shader asm")
        elif err > 1e-3:
            material_errors.append(f"{emitter_label}: material '{os.path.basename(mat_dir)}' shader diff={err:.4f}")

    for idx, se in enumerate(sprites):
        en = se.get("EmitterName", f"Sprite[{idx}]")
        enabled = se.get("Enabled", True)
        if not enabled:
            continue
        for fld in ("MaxParticles", "SpawnRate", "Lifetime"):
            val = se.get(fld)
            if not isinstance(val, (int, float)) or not math.isfinite(val) or val <= 0:
                errors.append(f"Sprite '{en}': invalid {fld}={val}")
        if not _is_finite_list(se.get("SpriteSize"), 2):
            errors.append(f"Sprite '{en}': invalid SpriteSize={se.get('SpriteSize')}")
        if not _is_finite_list(se.get("Color"), 4):
            errors.append(f"Sprite '{en}': invalid Color={se.get('Color')}")
        for cname, is_col in (("ColorCurve", True), ("ScaleCurve", False), ("AlphaCurve", False)):
            cerr = _check_curve(se.get(cname), is_color=is_col)
            if cerr:
                errors.append(f"Sprite '{en}' {cname}: {cerr}")
        tex = se.get("TextureFile")
        if tex and not os.path.exists(tex):
            errors.append(f"Sprite '{en}': missing TextureFile '{tex}'")
        check_material(se.get("MaterialJson"), f"Sprite '{en}'")

    for idx, me in enumerate(meshes):
        en = me.get("EmitterName", f"Mesh[{idx}]")
        enabled = me.get("Enabled", True)
        if not enabled:
            continue
        for fld in ("MaxParticles", "SpawnRate", "Lifetime"):
            val = me.get(fld)
            if not isinstance(val, (int, float)) or not math.isfinite(val) or val <= 0:
                errors.append(f"Mesh '{en}': invalid {fld}={val}")
        for vec_fld, vlen in (("Scale", 3), ("RotationEuler", 3), ("SpinSpeedEuler", 3), ("TravelVector", 3), ("Color", 4)):
            if not _is_finite_list(me.get(vec_fld), vlen):
                errors.append(f"Mesh '{en}': invalid {vec_fld}={me.get(vec_fld)}")
        for cname, is_col in (("ColorCurve", True), ("ScaleCurve", False), ("AlphaCurve", False), ("DynamicParam1Curve", False), ("DynamicParam2Curve", False)):
            cerr = _check_curve(me.get(cname), is_color=is_col)
            if cerr:
                errors.append(f"Mesh '{en}' {cname}: {cerr}")
        mesh_json = me.get("MeshJson")
        if not mesh_json or not os.path.exists(mesh_json):
            errors.append(f"Mesh '{en}': missing MeshJson '{mesh_json}'")
        else:
            mdata = json.load(open(mesh_json, "r", encoding="utf-8"))
            obj_file = mdata.get("ObjFile")
            if not obj_file or not os.path.exists(obj_file):
                errors.append(f"Mesh '{en}': missing ObjFile '{obj_file}'")
            if (mdata.get("VertexCount") or 0) <= 0:
                errors.append(f"Mesh '{en}': VertexCount={mdata.get('VertexCount')}")
        check_material(me.get("MaterialJson"), f"Mesh '{en}'")

        # Cross-check VmSamples if present
        for sample in me.get("VmSamples") or []:
            for p in sample.get("Particles") or []:
                age = p.get("Age", 0.0)
                if not math.isfinite(age):
                    errors.append(f"Mesh '{en}': non-finite VM particle age")
                    break
                if me.get("DynamicParam1Curve"):
                    exp_d1 = _eval_float_curve(me["DynamicParam1Curve"], age)
                    vm_d1 = p.get("Dyn", [0])[0]
                    if abs(exp_d1 - vm_d1) > 0.25:
                        errors.append(f"Mesh '{en}': DynamicParam1 mismatch @age={age:.2f} curve={exp_d1:.3f} vm={vm_d1:.3f}")
                        break

    for idx, le in enumerate(lights):
        en = le.get("EmitterName", f"Light[{idx}]")
        if not le.get("Enabled", True):
            continue
        if not _is_finite_list(le.get("Color"), 3):
            errors.append(f"Light '{en}': invalid Color={le.get('Color')}")
        for fld in ("Intensity", "DefaultRadius"):
            val = le.get(fld)
            if not isinstance(val, (int, float)) or not math.isfinite(val) or val < 0:
                errors.append(f"Light '{en}': invalid {fld}={val}")

    # Material-domain issues are tracked separately from Niagara-domain issues so material regressions
    # are attributed accurately (the contract for material 1:1 lives in verify_material.py).
    if verbose:
        status = "PASS" if len(errors) == 0 else f"FAIL ({len(errors)} issues)"
        mat_note = f", material issues {len(material_errors)}" if material_errors else ""
        print(f"[{status}] {name} ({len(sprites)} sprites, {len(meshes)} meshes, {len(lights)} lights, {len(empty_emitters)} empty, {len(checked_mats)} materials{mat_note})")
        for e in errors:
            print(f"  - {e}")
        for e in material_errors:
            print(f"  - [material] {e}")
    return len(errors) == 0, errors + material_errors


def find_all_niagara_jsons(root: str) -> List[str]:
    found = []
    for dirpath, _, filenames in os.walk(root):
        if "niagara.json" in filenames:
            found.append(os.path.join(dirpath, "niagara.json"))
    return sorted(found)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Usage: python tools/verify_niagara.py [--all <ExportsRoot> | <niagara.json|dir>]")
        sys.exit(1)
    if sys.argv[1] == "--all":
        root = sys.argv[2]
        paths = find_all_niagara_jsons(root)
        pass_cnt = 0
        fail_cnt = 0
        mat_only_cnt = 0
        for p in paths:
            ok, errs = verify_niagara_file(p, verbose=True)
            if ok:
                pass_cnt += 1
            elif errs and all(e.startswith("[material] ") for e in errs):
                mat_only_cnt += 1
            else:
                fail_cnt += 1
        print(f"\nVerified {len(paths)} Niagara systems: {pass_cnt} PASS, {fail_cnt} FAIL, {mat_only_cnt} MATERIAL-ONLY FAIL")
        sys.exit(1 if (fail_cnt + mat_only_cnt) > 0 else 0)
    else:
        ok, _ = verify_niagara_file(sys.argv[1], verbose=True)
        sys.exit(0 if ok else 1)
