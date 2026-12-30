# IKP_Projekat_28

## Application-layer protocol over TCP: device registers

**Step 0 is an initial Visual Studio template.** The planned IKP course project
will use a custom TCP protocol inspired by Modbus TCP to read and write device
registers and digital outputs. Both programs currently print their names and
exit. Networking and device simulation are still to come.

## Repository structure

- `Documentation/` will hold the specification, diagrams, and results.
- `Project28/Project28.sln` contains four native C++ projects.
  - `Common/` is a static library for future data structures and protocol code.
  - `NetworkLib/` is a static library for future WinSock2 TCP functions.
  - `Server/` is the console application that will simulate the device.
  - `Client/` is the console application that will send requests.

Both applications reference both libraries and link against Ws2_32.lib.

## Build and run on Windows

1. Install Visual Studio 2022 with **Desktop development with C++**, MSVC
   v143 for x86 and x64, and a Windows 10 SDK.
2. Open `Project28/Project28.sln` in Visual Studio.
3. Choose Debug or Release and x64 or x86 (Win32). Select **Build > Build
   Solution** (Ctrl+Shift+B).
4. In Solution Explorer, right-click **Server**, choose **Set as Startup
   Project**, and press Ctrl+F5. Repeat with **Client**.

The expected output is `Project 28 - Server` or `Project 28 - Client`.
Either program can run independently.
