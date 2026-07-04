#!/usr/bin/env python3
"""Generate <design>.peri.xml from an Efinity ISF, headless (no GUI).

Creates an empty peripheral design for the target device, runs the ISF to
populate GPIO/pin assignments, and saves the interface XML that the classic
Efinity flow loads automatically as <design>.peri.xml.

Run through the Efinity Python (build.sh sources the environment first):
    python gen_peri.py <design> <device> <isf_file>
"""
import os
import sys

sys.path.append(os.path.join(os.environ["EFXPT_HOME"], "bin"))
from api_service.design import DesignAPI


def main() -> int:
    if len(sys.argv) != 4:
        print("usage: gen_peri.py <design> <device> <isf_file>", file=sys.stderr)
        return 2
    design_name, device_name, isf_file = sys.argv[1:4]

    design = DesignAPI(is_verbose=True)
    design.create(design_name, device_name, path=".", overwrite=True)

    ok, _issues = design.import_design(isf_file, gen_issue_csv=True)
    if not ok:
        print(f"ERROR: failed to import ISF '{isf_file}' (see import_issue.csv)", file=sys.stderr)
        return 1

    design.save()
    print(f"Wrote {design_name}.peri.xml")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
