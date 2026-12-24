import unreal, os, json, time, traceback

base = "/Users/dblab/Development/Operations/unreal-engine/Unreal Project/signature-required/signature-required-blend/tools/ue"
exec(open(os.path.join(base, "ue_import.py")).read(), globals())

job = json.load(open(os.path.join(base, "job.json")))
f, p = log_open(job["name"] + ".log")
f.write("JOB %s items=%d\n" % (job["name"], len(job["items"])))
try:
    for i, it in enumerate(job["items"]):
        t0 = time.time()
        if not os.path.exists(it["src"]):
            f.write("[%02d] MISSING %s\n" % (i, it["src"])); f.flush(); continue
        task, paths, err = import_file(it["src"], it["dest"], it.get("name"))
        n = len(paths)
        classes = {}
        for x in paths:
            cls = x.split("/")[-1].split(".")[-1]
            classes[cls] = classes.get(cls, 0) + 1
        f.write("[%02d] %-34s -> %-42s %.1fs paths=%d %s %s\n" % (i, os.path.basename(it["src"]), it["dest"], time.time() - t0, n,
                ("ERR:" + err) if err else "", ("SAMPLE:" + str(paths[:3])) if job.get("verbose") else ""))
        f.flush()
    f.write("DONE\n")
except Exception:
    f.write(traceback.format_exc())
finally:
    f.close()
