"""Compare unchanged native/ARM benchmark fixtures at two fixed revisions."""
import json
import pathlib
import statistics
import subprocess
import sys

root = pathlib.Path(sys.argv[1])
mode = sys.argv[2]
if mode == "speed":
    data = {}
    for label in ("base-first", "current-first", "current-second", "base-last"):
        path = root / (label + ".json")
        rows = {}
        for row in json.loads(path.read_text())["benchmarks"]:
            if row.get("error_occurred"):
                raise RuntimeError(row)
            if row.get("run_type") == "iteration":
                assert row["time_unit"] == "ns"
                rows.setdefault(row["run_name"], []).append(row["cpu_time"])
        registered = root / ("base-registered.txt" if label.startswith("base") else "current-registered.txt")
        assert set(rows) == set(registered.read_text().splitlines())
        assert all(len(v) == 5 for v in rows.values())
        data[label] = {k: statistics.median(v) for k, v in rows.items()}
    assert all(set(x) == set(data["base-first"]) for x in data.values())
    print("| Case | Base first | Current first | Current second | Base last |")
    print("|---|---:|---:|---:|---:|")
    for k in sorted(data["base-first"]):
        print("| " + k + " | " + " | ".join(f"{x[k]:.4f}" for x in data.values()) + " |")
else:
    def sizes(folder):
        result = {}
        for obj in sorted(folder.rglob("*.o")):
            size = subprocess.check_output(["arm-none-eabi-size",str(obj)],text=True).splitlines()[-1].split()[:3]
            frames = [int(line.rsplit("\t",2)[1]) for line in obj.with_suffix(".su").read_text().splitlines()]
            result[str(obj.relative_to(folder))] = (*map(int,size),max(frames,default=0))
        return result
    base, current = sizes(root/"base"), sizes(root/"current")
    assert base and set(base)==set(current)
    print("| Probe | Base text/data/bss/frame | Current text/data/bss/frame |")
    print("|---|---|---|")
    for k in base:
        print("| "+k+" | "+"/".join(map(str,base[k]))+" | "+"/".join(map(str,current[k]))+" |")
