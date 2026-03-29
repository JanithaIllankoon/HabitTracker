Set WshShell = CreateObject("WScript.Shell")
Set wmi = GetObject("winmgmts://./root/cimv2")

Do
    Set procs = wmi.ExecQuery("Select * from Win32_Process Where Name = 'server.exe'")
    If procs.Count = 0 Then
        WshShell.CurrentDirectory = "C:\1 - Knowledge and Skills\SimpleServer"
        WshShell.Run chr(34) & "C:\1 - Knowledge and Skills\SimpleServer\server.exe" & Chr(34), 0, False
    End If
    WScript.Sleep 5000
Loop
