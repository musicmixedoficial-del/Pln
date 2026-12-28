# Ambil kode hash native dari NativeDB, hanya yang dipakai gore_vofda.cpp
import json, re, sys, urllib.request

URL = "https://raw.githubusercontent.com/alloc8or/gta5-nativedb-data/master/natives.json"
src = open("gore_vofda.cpp").read()
need = sorted(set(re.findall(r"call\(([A-Z_0-9]+)", src)))

data = json.load(open(sys.argv[1]) if len(sys.argv) > 1 else urllib.request.urlopen(URL))
found = {info["name"]: h for space in data.values() for h, info in space.items()}

missing = [n for n in need if n not in found]
if missing:
    sys.exit("Native tidak ketemu: " + ", ".join(missing))

with open("natives.h", "w") as f:
    for n in need:
        f.write(f"static const uint64_t {n} = {found[n]}ULL;\n")
print(len(need), "native")
