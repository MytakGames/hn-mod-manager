# Puts tools/workshop_text_<lang>.py into locales/<lang>.json under "workshop_text", with the
# fingerprint of the English Workshop description each translation was made from.
# Source texts: the manager's cache (%AppData%\HNModManager\cache\workshop.json), so run the
# manager once first. Usage: python tools/bundle_workshop_text.py it
import collections, importlib.util, json, os, sys

def fingerprint(text):  # FNV-1a 64, same as textFingerprint() in src/core/Workshop.cpp
    h = 1469598103934665603
    for b in text.encode("utf-8"):
        h = ((h ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return "%016x" % h

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
lang = sys.argv[1] if len(sys.argv) > 1 else "it"
spec = importlib.util.spec_from_file_location("t", os.path.join(root, "tools", f"workshop_text_{lang}.py"))
mod = importlib.util.module_from_spec(spec); spec.loader.exec_module(mod)
cache = os.path.join(os.environ.get("HN_DATA_DIR") or os.path.join(os.environ["APPDATA"], "HNModManager"), "cache", "workshop.json")
source = {e["id"]: e["description"] for e in json.load(open(cache, encoding="utf-8")) if e.get("found")}
path = os.path.join(root, "locales", f"{lang}.json")
data = json.load(open(path, encoding="utf-8"), object_pairs_hook=collections.OrderedDict)
out = collections.OrderedDict()
for wid, text in mod.TEXT.items():
    if wid not in source:
        print("not in the cache, skipped:", wid); continue
    out[wid] = collections.OrderedDict([("source", fingerprint(source[wid])), ("text", text)])
data["workshop_text"] = out
with open(path, "w", encoding="utf-8") as f:
    json.dump(data, f, ensure_ascii=False, indent=2); f.write("\n")
print(f"{len(out)} translations written to locales/{lang}.json")
