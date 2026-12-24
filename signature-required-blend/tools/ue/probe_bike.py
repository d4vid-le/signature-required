import unreal, os, time, traceback

f, p = log_open("probe_bike.log")
try:
    src = os.path.join(SRC_ROOT, "bike-hero", "exports", "dblab_fixie.glb")
    f.write("SRC %s exists=%s\n" % (src, os.path.exists(src)))
    t0 = time.time()
    task, paths, err = import_file(src, GAME_ROOT + "/Bike", "dblab_fixie")
    f.write("IMPORT %.1fs err=%s\n" % (time.time() - t0, err))
    for x in paths:
        f.write("  PATH %s\n" % x)
    f.write("--- assets under %s/Bike\n" % GAME_ROOT)
    for cls, name in assets_under(GAME_ROOT + "/Bike"):
        f.write("  %s | %s\n" % (cls, name))
except Exception:
    f.write(traceback.format_exc())
finally:
    f.close()
print("@@DONE@@")
