@echo off
setlocal

if "%1" == "nested" (
  set _sparcosruncmd=..\sparcos -h:120 ..\c_tests\sparcos.elf
)

if "%1" == "armos" (
  set _sparcosruncmd=..\..\armos\armos -h:120 ..\..\armos\bin\sparcos
)

if "%1" == "rvos" (
  set _sparcosruncmd=..\..\rvos\rvos -h:120 ..\..\rvos\linux\sparcos
)

if "%1" == "x64os" (
  set _sparcosruncmd=..\..\x64os\x64os -h:120 ..\..\x64os\bin\sparcos
)

if "%_sparcosruncmd%" == "" (
  set _sparcosruncmd=..\sparcos
)

set outputfile=test_sparcos.txt
echo %date% %time% >%outputfile%

set _elflist=primes sieve e ttt mm unformatted arrays complexmath recursion int64bits characters
set _folderlist=bin0 bin1 bin2 bin3 binfast

( for %%a in (%_elflist%) do (
    echo test %%a
    for %%f in (%_folderlist%) do (
        echo test %%f/%%a>>%outputfile%
        %_sparcosruncmd% %%f\%%a.elf >>%outputfile%
    )
))

echo %date% %time% >>%outputfile%
dos2unix %outputfile%
diff -b baseline_%outputfile% %outputfile%

:eof

