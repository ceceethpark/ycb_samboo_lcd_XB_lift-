import subprocess, os

repo = r"c:\Users\thpark\SynologyDrive\6k2jvr_work\prj-stm32ide\vcu\samboo\ycb_samboo_lcd_XB_lift"

def run(cmd):
    r = subprocess.run(cmd, cwd=repo, capture_output=True, text=True, shell=True)
    print("CMD:", cmd)
    print(r.stdout)
    if r.stderr:
        print("STDERR:", r.stderr)
    print()

run("git status --short")
run("git add class/stm32_io/stm32_io.cpp fix_lock.py")
run('git commit -m "[SAFETY] startup lock auto-release when FNR+cruse neutral"')
run("git log --oneline -3")
run("git push")
