@echo off
setlocal
set apps=hidave tprintf tm tmuldiv ttt sieve e tstr targs tbits t tao ^
          tcmp ttypes tarray trw trw2 terrno mm_old ttime fileops tpi ^
          t_setjmp td tf tap tphi mm ts glob nantst pis tfo sleeptm ^
          nqueens nq1d tdir lenum tex trename triangle fact tld ff ^
          an ba fopentst tmmap tgets tenv na termiosf wumpus taux tsqrt tfpnan tunwind mandle printint simple tatomic tpopcnt tregex tsimplef
for %%a in (%apps%) do (
    echo %%a
    for %%o in (0 1 2 3 fast) do (
        call "%~dp0m.bat" %%a %%o || exit /b 1
    )
)
for %%a in (esp esp7 sievesp tttsp tttusp twindow) do (
    echo %%a
    call "%~dp0ma.bat" %%a || exit /b 1
)
echo tf128
call "%~dp0maa.bat" tf128 || exit /b 1
echo sparcos
call "%~dp0msparcos.bat" || exit /b 1
exit /b 0
