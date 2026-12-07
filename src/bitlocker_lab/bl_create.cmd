@echo off
rem ============================================================================
rem  bl_create.cmd  -  Build a small BitLocker test volume for the book's
rem  "BitLocker" chapter hands-on (part02_06). Run ON a Windows host
rem  (e.g. WIN11JA114) in an ELEVATED (Administrator) command prompt.
rem
rem  Why small: a full 1 GB BitLocker VHD is incompressible (ciphertext) and
rem  cannot go in the public repo. This makes a ~40 MB fixed VHD instead, so the
rem  decrypt + MFT hands-on is reproducible on any OS from a repo-sized sample.
rem
rem  What it makes (steps 1-4 below):
rem    1. a %SIZE% MB fixed VHD, MBR, one NTFS partition (label BLTEST), as X:
rem    2. seed files: \Documents\report.docx, \secret.txt, \test.txt
rem    3. BitLocker XTS-AES-128, protected by BOTH a user password
rem       (hellobitlocker) and a numerical recovery key; full encryption
rem    4. create then DELETE \to_be_deleted.txt AFTER encryption, so a deleted
rem       MFT record remains for the mft_decode / usn_deleted hands-on; detach
rem
rem  You type the password "hellobitlocker" twice at the manage-bde prompt.
rem  *** SAVE the "Numerical Password" printed by manage-bde -protectors -get. ***
rem  That recovery key is what dislocker needs on the Linux analysis side. Each
rem  run generates a NEW recovery key; the password stays hellobitlocker.
rem
rem  Override params before running if needed:
rem    set VHD=C:\bl_test_small.vhd
rem    set SIZE=40              (MB; 40 works; too-small volumes are refused by
rem                             BitLocker, so raise further if -on errors)
rem
rem  Analysis side (Linux, see part02_06). Find the partition-1 offset first
rem  (the "-FVE-FS-" signature; 1 MiB or 65536 depending on alignment), then:
rem    dislocker-fuse -V bl_test_small.vhd -O <off> -p<recovery-key> -- /mnt/bl
rem    dislocker-fuse -V bl_test_small.vhd -O <off> -u"hellobitlocker"  -- /mnt/bl
rem    mft_decode /mnt/bl/dislocker-file      # MFT investigation (report.docx etc.)
rem ============================================================================
setlocal
if "%VHD%"==""  set VHD=C:\bl_test_small.vhd
if "%SIZE%"=="" set SIZE=40

rem --- step 1: create + attach + format a fixed VHD, assign X: ---
> "%TEMP%\mkbl.txt" (
  echo create vdisk file="%VHD%" maximum=%SIZE% type=fixed
  echo select vdisk file="%VHD%"
  echo attach vdisk
  echo convert mbr
  echo create partition primary
  echo format fs=ntfs quick label=BLTEST
  echo assign letter=X
)
diskpart /s "%TEMP%\mkbl.txt"

rem --- step 2: seed content ---
mkdir X:\Documents
echo Report > X:\Documents\report.docx
echo secret > X:\secret.txt
echo tmp    > X:\test.txt

rem --- step 3: BitLocker protectors + turn ON (full XTS-AES-128) ---
echo.
echo [*] Type the password "hellobitlocker" (twice) at the next prompt.
manage-bde -protectors -add X: -pw
manage-bde -protectors -add X: -rp
manage-bde -on X: -em xts_aes128
echo.
echo [*] Encrypting (small volume, a few seconds). Checking status...
timeout /t 8 >nul
manage-bde -status X:
echo.
echo [*] Recovery key -- SAVE the "Numerical Password" shown below:
manage-bde -protectors -get X:

rem --- step 4: create then delete a file AFTER encryption, then detach ---
echo deleteme > X:\to_be_deleted.txt
del X:\to_be_deleted.txt
> "%TEMP%\detbl.txt" (
  echo select vdisk file="%VHD%"
  echo detach vdisk
)
diskpart /s "%TEMP%\detbl.txt"
del "%TEMP%\mkbl.txt" "%TEMP%\detbl.txt" 2>nul

echo.
echo [*] Done. VHD = %VHD%
echo [*] Copy the VHD and the recovery key to the case folder for analysis.
endlocal
