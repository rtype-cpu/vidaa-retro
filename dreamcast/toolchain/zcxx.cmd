@echo off
"D:\AI\TV\tools\zig\zig-x86_64-windows-0.17.1\zig.exe" c++ -target arm-linux-gnueabihf.2.31 -mcpu=cortex_a73 %*
