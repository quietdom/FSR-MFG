@echo off
title LarpCity - Series S (Menyoo + OptiScaler XeFG)
cd /d "C:\path\to\LarpCity-experimental\Larp"
powershell -NoProfile -ExecutionPolicy Bypass -File ".\bin\launch.ps1" -SeriesS %*
pause
