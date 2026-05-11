f = "c:/Users/thpark/SynologyDrive/6k2jvr_work/prj-stm32ide/vcu/samboo/ycb_samboo_lcd_XB_lift/class/stm32_io/stm32_io.cpp"
txt = open(f, "r", encoding="utf-8").read()

OLD = (
    "\tif (_startupLocked) {\n"
    "\t\tgCurrentSwitch.fnr   = 0;\n"
    "\t\tgCurrentSwitch.cruse = 0;\n"
    "\t\tgCurrentSwitch.leap  = 0;\n"
    "\t\tpDataClass->Leap_TimeOut = 0;\n"
    "\t\tleapState = 0;\n"
    "\t\treturn;\n"
    "\t}"
)

NEW = (
    "\tif (_startupLocked) {\n"
    "\t\tif (gCurrentSwitch.fnr == 0 && gCurrentSwitch.cruse == 0) {\n"
    "\t\t\t_startupLocked = false;\n"
    "\t\t\tprintf(\"[SAFETY] switch neutral -> lock released\\r\\n\");\n"
    "\t\t} else {\n"
    "\t\t\tgCurrentSwitch.fnr   = 0;\n"
    "\t\t\tgCurrentSwitch.cruse = 0;\n"
    "\t\t\tgCurrentSwitch.leap  = 0;\n"
    "\t\t\tpDataClass->Leap_TimeOut = 0;\n"
    "\t\t\tleapState = 0;\n"
    "\t\t\treturn;\n"
    "\t\t}\n"
    "\t}"
)

print("OLD found:", OLD in txt)
txt2 = txt.replace(OLD, NEW, 1)
open(f, "w", encoding="utf-8").write(txt2)
print("done, changed:", txt != txt2)
