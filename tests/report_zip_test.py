"""report_zip_test.py <skylanders_report_zip_test's exe>: the sample it writes opens with Python's zipfile. Stdlib only."""
import os
import subprocess
import sys
import tempfile
import zipfile

with tempfile.TemporaryDirectory() as folder:
    path = os.path.join(folder, "sample.zip")
    subprocess.run([sys.argv[1], path], check=True)
    with zipfile.ZipFile(path) as z:
        assert z.testzip() is None, "a file in it is damaged"
        names = z.namelist()
        assert names == ["report.txt", "picture.png"] + ["last-seconds/0%d_%ss-before.jpg" % (i, s) for i, s in
                                                          ((1, "1.4"), (2, "0.9"), (3, "0.4"))], names
        assert z.read("report.txt").decode("utf-8").startswith("caf\u00e9\n"), "the text"
        assert z.read("picture.png") == b"p" * 3000 and z.read(names[2]) == b"1" * 500, "the pictures"
        assert z.getinfo("picture.png").date_time == (2026, 12, 28, 14, 32, 6), "the date"
print("report_zip: opens with zipfile")
