\page jam-getting Getting Jam

Platinum versions a complete Jam snapshot in this repository. Other
projects copy the entry scripts and run @c init, which installs
the snapshot from the distribution.

@verbatim
- jam.sh
- jam.bat
- [jam]
    - Jambase
    - [meta]
    - [lib]
    - [src]
    - [bin]
@endverbatim

@c jam/ is the versioned runtime: the Jambase, Jam libraries,
sources for the host binary, packaged binaries, and snapshot metadata.
Project modules live in the project, outside that tree.

@section jam-getting-scripts Entry Scripts

Two scripts start Jam. @c jam.sh runs on POSIX hosts. @c jam.bat runs
on Windows. They select the installed Jambase and the host binary,
so the project working directory stays the current directory of the
invocation. @c Jamconfigure and @c Jamfile are therefore found in the
project.

When @c JAM_ROOT is not set, it defaults to @c jam below the directory
that contains the entry script. An external @c JAM_ROOT is any directory
the user sets. The scripts refer to a specific version. Download settings
are described in @ref jam-getting-download.

The scripts select a host ID and start the host binary under
@c JAM_ROOT/bin, in the subdirectory named by that host ID,
passing @c -f with @c JAM_ROOT/Jambase. The initial host IDs are
@c windows-x64, @c linux-x64, and @c macos-universal. macOS always
selects @c macos-universal.

@section jam-getting-init Initialization

The entry scripts own the @c init command and consume it before they
invoke the Jam executable. @c init exits without running a project
build. It accepts repeated @c --header arguments for download headers
and ignores other arguments that follow the command. It does not create
or modify project files. See @ref jam-getting-download-headers.

The pin is the snapshot version the scripts require. It matches
@c meta/version under @c JAM_ROOT. A newer snapshot is taken by replacing
both scripts with the pair from that release, then running @c init.

When the snapshot is absent, or when it is valid and its version differs
from the pin, @c init downloads the pinned archive into a temporary
directory, extracts it, checks the format revision, the version, and the
@c contents size inventory, and replaces @c JAM_ROOT atomically. If the
operation fails or is interrupted, any existing snapshot stays in place.
Downloading requires @c curl or @c wget on POSIX hosts, @c curl.exe on
Windows, and @c tar on every host. When the snapshot is present, valid,
and already at the pin, @c init only builds the selected host binary if
that binary is missing. When the snapshot is present but invalid,
@c init fails and leaves the tree. Remove @c JAM_ROOT and run @c init to
install a new snapshot.

A normal invocation never downloads. It requires a snapshot whose
version matches the pin and whose format revision is supported. If the
selected host binary is missing, the script may build that binary from
@c src/ under @c JAM_ROOT. If no compiler is available, it fails with an
error that identifies the missing host binary and the compiler
requirement. If the snapshot is absent, invalid, or names a different
snapshot than the pin, it fails with an instruction to run @c init.

On Windows a packaged @c windows-x64 binary is checked in under
@c jam/bin/windows-x64/. Other hosts build the host binary under
@c jam/bin/ from @c jam/src/ with @c cc on first use. A
published snapshot includes binaries for @c windows-x64, @c linux-x64,
and @c macos-universal.

@section jam-getting-download Download Configuration

The entry scripts support project-specific download settings through
two optional files beside @c jam.sh and @c jam.bat, independently of
the current working directory and @c JAM_ROOT. These settings apply
only to the Jam snapshot download. They do not configure downloads
performed by the installed Jam runtime or project build rules.

@subsection jam-getting-download-root Distribution Root

@c JAM_DIST_ROOT is the HTTP(S) base URL for snapshot assets. The
built-in default is
@c https://github.com/Pt-Framework/Pt/releases/download. Published
releases use the tag @c jam-<version> and provide @c jam.sh, @c jam.bat,
@c jam.tar.gz, and @c jam.tar.gz.sha256 for manual verification. A mirror
must serve the same @c jam-<version>/jam.tar.gz layout below its base
URL.

When @c JAM_DIST_ROOT is unset or empty, the scripts read @c .jam-dist-root
from the directory that contains the entry script. This file must contain
only the download base URL, encoded as UTF-8 without a BOM or line ending.
For example, its contents may be:

@verbatim
https://downloads.example.org/jam
@endverbatim

A non-empty @c JAM_DIST_ROOT environment variable takes precedence
over the file. If the file is missing or empty, the scripts use the
built-in default URL.

@subsection jam-getting-download-headers Download Headers

@c .jam-dist-headers contains one complete HTTP header per line, without
a @c header keyword or surrounding quotes. Use a plain text file without
a BOM. Blank lines and lines beginning with @c # are ignored. Both LF
and CRLF line endings are supported. For example:

@verbatim
X-Project: platinum
X-Api-Key: ${MY_API_KEY}
Authorization: Bearer ${MY_TOKEN}
@endverbatim

Each line may contain at most one @c ${NAME} placeholder, at any position
in the line. The scripts replace it with the value of the named
environment variable inherited from the invoking process. A missing or
empty variable produces an empty string. Inserted values are not expanded
again. Braces are reserved for the placeholder syntax. The same file
syntax is used on Windows, Linux, and macOS.

The header file is read only when @c init actually downloads an archive.
Its headers are appended after any headers supplied through repeated
@c --header arguments, for example:

@code
./jam.sh init --header "X-Project: platinum"
@endcode

Keep secrets in environment variables rather than committing literal
credentials to the project. The downloaders follow redirects, and custom
headers can also be sent to redirected hosts. Use credentials only with
distribution endpoints and redirect destinations that you trust.

@section jam-getting-load Loading Modules

@c Load is the rule that loads Jam runtime files. A relative name is
resolved through the search path. The first entry is @c lib/ under
@c JAM_ROOT. @c JamModuleDir appends directories behind that entry,
rejects empty or non-directory paths, and skips duplicate entries. A
project file supplements the runtime and does not override a same-named
snapshot file.

An optional @c Jamlocal in the project root is included once before the
phase branch. A project registers directories there so every phase sees
them, because every process reads @c Jamlocal again; calling
@c JamModuleDir from @c Jamconfigure or @c Jamfile applies only to the
rest of that process. For example:

@code
JamModuleDir Jamlib ;
Load company-tools.jam ;
@endcode

first tests:

@verbatim
<JAM_ROOT>/lib/company-tools.jam
Jamlib/company-tools.jam
@endverbatim

The first existing file is loaded. If no file exists, the error
identifies the requested name and the checked locations. A missing
@c Jamlocal is not an error.
