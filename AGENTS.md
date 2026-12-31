# GLOBAL PROJECT INSTRUCTIONS — STRICT IKP COURSE COMPLIANCE

## 1. Primary objective

This is a university project for the Industrial Communication
Protocols (IKP) course, Project 28.

The most important requirement throughout the entire project
is strict compliance with the laboratory exercises, provided
course materials and official project specification.

Successful compilation and correct functionality alone
are not sufficient.

The implementation must also follow the technologies,
libraries, programming style, architectural patterns and
implementation techniques demonstrated in the course.

Apply these rules to every future implementation step.

## 2. Reference materials

Use the following materials as the primary references:

- projekat-28.pdf
- Pravila Polaganja.pdf
- Vjezbe1.pdf
- Vjezbe1.1.pdf
- Vjezbe2.pdf
- Vjezbe3.pdf
- Praktikum mreze.pdf
- Osnove racunarskih mreza - primeri.zip
- 2. Konkurentno -skripta i zadaci.7z
- TestCounters2.zip
- PubSub_project-main.zip

The PubSub project is an organizational reference from
the same university course, not a source of mandatory
business logic.

Locate and inspect these materials if available locally.

If relevant course materials are unavailable, explicitly
report which materials are missing. Do not pretend that
you have inspected unavailable files.

Do not copy course materials or the reference project
into the Git repository without explicit permission.

## 3. Source of truth

Apply the following order of authority:

1. Official Project 28 specification.
2. Explicit instructions and requirements from assistants.
3. Laboratory exercises and practical materials.
4. Approved Project 28 architecture and protocol contract.
5. Project 27 organizational patterns.

If a conflict exists between these sources, report it
before implementing the affected functionality.

Do not silently introduce new architectural decisions.

## 4. Programming language and style

Use C/C++ in the procedural programming style demonstrated
in the IKP exercises.

Prefer:

- struct
- typedef
- enum
- #define
- Constants
- Ordinary functions
- Raw pointers
- Ordinary arrays
- Explicit memory management
- Separate .h and .cpp files
- Standard C headers
- Clear return values
- Explicit error checking

Follow the naming conventions and code organization
demonstrated in the laboratory examples.

Keep implementations straightforward, readable and suitable
for a student to understand and explain during the defense.

Do not introduce modern C++ abstractions merely because
they are considered industry best practices.

## 5. Development environment

Use the existing configuration:

- Windows.
- Visual Studio 2022.
- MSVC.
- Platform Toolset v143.
- Windows SDK.
- Conventional .sln and .vcxproj projects.
- Static libraries.
- Console applications.

Preserve the existing solution and project organization.

Do not introduce alternative build systems.

## 6. Data structures

All required data structures must be implemented manually.

Follow the algorithms and representations demonstrated in
Vjezbe1.pdf and Vjezbe1.1.pdf.

Required structures include:

- Singly linked list.
- FIFO queue.
- Circular buffer.
- Hash table.

Do not use STL containers as replacements for manually
implemented data structures.

Do not use:

- std::vector
- std::list
- std::queue
- std::deque
- std::map
- std::unordered_map
- std::stack
- std::set

Use explicit allocation, deallocation and pointer manipulation
in accordance with the laboratory examples.

Prefer malloc() and free() where dynamic allocation is
required and appropriate.

Every data structure must have dedicated correctness tests.

## 7. Networking

Use exclusively native WinSock2 networking APIs for
the application.

Follow the examples in Praktikum mreze.pdf and the
provided WinSock source code.

Relevant APIs include:

- WSAStartup()
- WSACleanup()
- socket()
- bind()
- listen()
- accept()
- connect()
- send()
- recv()
- closesocket()
- shutdown()
- ioctlsocket()
- select()
- FD_ZERO()
- FD_SET()
- FD_ISSET()
- WSAGetLastError()
- htons()
- ntohs()

Use Ws2_32.lib.

Handle partial TCP reads and writes correctly.

Do not assume that a single recv() call returns
one complete application message.

Use non-blocking sockets and select(), as required
by the project specification.

Do not introduce alternative networking mechanisms
such as IOCP, overlapped I/O, Boost.Asio or external
networking frameworks.

## 8. Concurrent programming

When concurrency is necessary, follow the native
Windows API patterns demonstrated in Vjezbe2.pdf
and the provided concurrent programming exercises.

Use course-relevant mechanisms such as:

- CreateThread()
- CloseHandle()
- WaitForSingleObject()
- WaitForMultipleObjects()
- CRITICAL_SECTION
- CreateSemaphore()
- ReleaseSemaphore()

Only introduce synchronization mechanisms where
they are actually necessary.

IMPORTANT:

Project 28 requires the server to serve multiple
clients in a single thread using non-blocking sockets
and select().

Do not implement:

- A server thread pool.
- One server thread per client.
- std::thread.
- std::mutex.
- std::async.
- Additional server worker threads.

Do not copy the multithreaded server architecture
from reference Project 27.

## 9. Memory and resource management

Follow the explicit memory management demonstrated
in the course.

Ensure that:

- Every allocated memory block is properly released.
- Every socket is properly closed.
- Every created handle is properly released.
- Every initialization operation has appropriate cleanup.
- Allocation failures are handled.
- All application shutdown paths release resources.

Do not introduce unnecessary memory-management abstractions.

Do not copy intentional memory leaks from TestCounters2
or defects from older demonstration examples.

Use TestCounters2 as a reference for understanding
resource monitoring, not as production-quality code.

## 10. Protocol implementation

Follow the approved Project 28 protocol contract defined
in Protocol.h and Documentation/Protocol.md.

Use explicit byte-level serialization and deserialization.

Use network byte order for multi-byte numeric values.

Do not serialize raw structs by transmitting their
in-memory representation.

Preserve the agreed:

- Transaction ID.
- Length semantics.
- Function codes.
- Error codes.
- Maximum frame size.
- Device limits.
- Request and response formats.

Do not change the shared protocol without explicit approval.

## 11. Prohibited technologies and approaches

Do not introduce:

- Boost.
- NuGet packages.
- vcpkg.
- CMake.
- Third-party networking libraries.
- Third-party data structure libraries.
- External testing frameworks.
- Unnecessary object-oriented abstractions.
- Unnecessary design patterns.
- Unrequested architectural layers.
- Modern C++ language features merely for convenience.

Standard C/C++ language features and headers are not
automatically prohibited just because they are absent
from a slide.

However, if a feature significantly departs from the
course examples, explain the necessity and request
approval before introducing it.

Prefer a course-demonstrated alternative whenever one
is available and technically correct.

## 12. Team responsibilities

These instructions apply to both developers. Use the developer's
assigned role and the explicitly requested task to determine scope.
Do not assume either role. If the role is unclear, ask only when
the task does not establish the scope.

### Person 1 (Server)

- Circular receive buffer and tests.
- Outgoing FIFO message queue and tests.
- Response queue capacity and response reservation.
- Dynamic client connection list and tests.
- Device model.
- Non-blocking TCP server.
- select() server loop.
- Request parsing and validation.
- Protocol function execution.
- Partial receive and send handling.
- Fair request processing between clients.
- Graceful server shutdown.
- Server memory leak verification.
- Server-side documentation.

### Person 2 (Client and Testing)

- Client implementation.
- Pending transaction hash table.
- Client timeouts.
- Pipelining.
- Stress tests.
- Performance measurements.

### Shared responsibilities

Only implement work assigned to the other developer when explicitly
requested.

Shared protocol and networking components must remain
compatible with both developers' work.

## 13. Mandatory workflow for every implementation step

Before implementation:

1. Inspect the current repository.
2. Verify Git status.
3. Identify the relevant laboratory exercise.
4. Identify the relevant programming example.
5. Explain which course-demonstrated techniques will be used.
6. Identify any proposed departure from course materials.
7. Obtain approval before introducing significant departures.
8. Confirm that the task belongs to the current step.

During implementation:

- Modify only files relevant to the current task.
- Follow the existing project organization.
- Keep the implementation simple.
- Do not implement future steps prematurely.
- Do not modify unrelated functionality.

After implementation:

1. Build the solution using the actual MSVC toolchain.
2. Run relevant tests.
3. Verify that existing functionality remains unaffected.
4. Inspect git diff.
5. Perform the mandatory course compliance audit.
6. Report actual results and limitations.

Never claim that a build, test or source inspection
was performed if it was not.

## 14. Mandatory IKP compliance report

At the end of every implementation step, include a table:

| Implementation element |
| Course material and exact page or source file |
| Applied technique |
| Compliance status |

Also explicitly report:

- Which libraries and headers were introduced.
- Whether STL containers were used.
- Whether external dependencies were introduced.
- Whether the implementation follows the procedural
  programming style of the exercises.
- Whether any implemented technique was not demonstrated
  in the available course materials.
- Whether the changes respect the project specification.
- Whether the changes respect team responsibilities.

Course compliance must be verified against the actual
source code, not assumed from successful compilation.
