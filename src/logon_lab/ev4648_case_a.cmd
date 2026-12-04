@echo off
echo OUTBOUND ev4648 TEST CASE A
echo %date% %time%

net use * /delete /y

echo [%time%] A1 net use labshare BADPASS (wrong pw = en121 4648 / ja114 4625)
net use \\172.16.28.114\labshare /user:win11ja114\endoaki BADPASS

echo [%time%] A2 net use labshare MYPASSWORD (ok = en121 4648 / ja114 4624 type3)
net use \\172.16.28.114\labshare /user:win11ja114\endoaki %MYPASSWORD%

echo [%time%] A3 dir labshare
dir \\172.16.28.114\labshare

echo [%time%] A4 type secret.txt
type \\172.16.28.114\labshare\secret.txt

echo [%time%] A5 cleanup
net use \\172.16.28.114\labshare /delete
