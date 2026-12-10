Set shell = CreateObject("WScript.Shell")
base = Left(WScript.ScriptFullName, InStrRev(WScript.ScriptFullName, "\"))
rc = shell.Run("""" & base & "NetFx48Installer-silent.bat""", 0, True)
WScript.Quit rc
