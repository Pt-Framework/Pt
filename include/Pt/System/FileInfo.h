/*
 * Copyright (C) 2006-2013 Marc Boris Duerner
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * As a special exception, you may use this file as part of a free
 * software library without restriction. Specifically, if other files
 * instantiate templates or use macros or inline functions from this
 * file, or you compile this file and link it with other files to
 * produce an executable, this file does not by itself cause the
 * resulting executable to be covered by the GNU General Public
 * License. This exception does not however invalidate any other
 * reasons why the executable file might be covered by the GNU Library
 * General Public License.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 */

#ifndef Pt_System_FileInfo_h
#define Pt_System_FileInfo_h

#include <Pt/System/Api.h>
#include <Pt/System/Path.h>
#include <Pt/DateTime.h>
#include <Pt/String.h>
#include <Pt/Types.h>
#include <string>

namespace Pt {

namespace System {

/** @brief Provides information about a node in the file-system.

    The Pt::System::FileInfo class provides operations to query information
    about files and directories in the file system and to add, remove and
    modify them. %FileInfo objects can be created with a path, are assignable,
    comparable and can be used as keys for e.g. std::map. The path needs not
    to refer to existing items in the file system, when a %FileInfo object is
    constructed. It can be checked whether a file exists and what type of file
    it is, as shown in the following example:

    @code{.cpp}
    Pt::System::Path path("/tmp/logout.txt");
    Pt::System::FileInfo fi(path);

    if( fi.type() == Pt::System::FileInfo::File )
    {
        std::cout << fi.path().toLocal() << ": " << fi.size() << " bytes.\n";
    }
    else
    {
        std::cout << fi.path().toLocal() << " is invalid.\n";
    }
    @endcode

    A %FileInfo constructed with a path identifies that node. The same type
    is the directory entry of %DirectoryIterator: the iterator stores a
    %FileInfo whose path is the full path of the current entry, so the
    instance queries apply to that entry without joining the parent
    directory again. type() follows symbolic links and reports the kind of
    the target as %Invalid, %File or %Directory. isLink() does not follow
    and reports whether the path itself names a symbolic link.

    Most operations are available as non-member functions, so it is not
    neccessary to create temporary %FileInfo objects. Only the paths to
    files or directories are required to perform file system operations.
    The next example illustrates some of the non-member functions for file
    operations:

    @code{.cpp}
    try
    {
        Pt::System::Path tmp1("/tmp/tmpfile1");
        Pt::System::Path tmp2("/tmp/tmpfile2");

        // create a temporary file
        Pt::System::FileInfo::createFile(tmp1);

        // move it to a new location
        Pt::System::FileInfo::move(tmp1, tmp2);

        // remove the file
        Pt::System::FileInfo::remove(tmp2);
    }
    catch(const Pt::System::AccessFailed& e)
    {
        std::cerr << "file error: " << e.resource() << std::endl;
    }
    @endcode

    The code shown above creates a file, moves it to a new location and
    finally deletes it. If an operation fails, for example because the file
    could not be created, an exception of type %AccessFailed is thrown. This
    is also the case for all other operations such as size(), createFile(),
    createDirectory(), resize() and remove(). The exception reports the name
    of the resource that could not be accessed.

    @ingroup Pt-System-FileSystem
*/
class PT_SYSTEM_API FileInfo
{
    public:
        /** @brief Kind of a file-system node after following symbolic links.
        */
        enum Type
        {
            Invalid = 0,   //!< No node at the path, or the target cannot be accessed
            Directory = 1, //!< Directory
            File = 2       //!< Regular file
        };

        //! @brief File permission flags.
        enum Perms
        {
            NoPerms     = 0,      //!< No permissions
            OwnerRead   = 0400,   //!< Owner read permission
            OwnerWrite  = 0200,   //!< Owner write permission
            OwnerExec   = 0100,   //!< Owner execute permission
            OwnerAll    = 0700,   //!< All owner permissions
            GroupRead   = 040,    //!< Group read permission
            GroupWrite  = 020,    //!< Group write permission
            GroupExec   = 010,    //!< Group execute permission
            GroupAll    = 070,    //!< All group permissions
            OthersRead  = 04,     //!< Others read permission
            OthersWrite = 02,     //!< Others write permission
            OthersExec  = 01,     //!< Others execute permission
            OthersAll   = 07,     //!< All others permissions
            AllPerms    = 0777,   //!< All basic permissions
            SetUid      = 04000,  //!< Set-user-ID on execute
            SetGid      = 02000,  //!< Set-group-ID on execute
            StickyBit   = 01000,  //!< Sticky bit
            PermMask    = 07777,  //!< All valid permission bits
            UnknownPerms = 0xFFFF //!< Permissions not known
        };

        //! @brief Options for modifying permissions.
        enum PermOptions
        {
            PermReplace  = 1, //!< Replace permissions entirely
            PermAdd      = 2, //!< Add permission bits
            PermRemove   = 4, //!< Remove permission bits
            PermNoFollow = 8  //!< Do not follow symbolic links
        };

    public:
        //! @brief Default constructor
        FileInfo()
        {}

        /** @brief Constructs from the path.
        */
        explicit FileInfo(const Path& path);

        /** @brief Constructs from the path.
        */
        explicit FileInfo(const Pt::String& path);

        /** @brief Constructs from the path.
        */
        explicit FileInfo(const char* path);

        //! @brief Destructor
        ~FileInfo()
        {}

        //! @brief Clears the state.
        void clear();

        /** @brief Returns the full path of node in the file-system

            This method may return a relative path, or a fully qualified one
            depending on how this object was constructed.
        */
        const Path& path() const
        { return _path; }

        //! @brief Returns the file size.
        Pt::uint64_t size() const
        { return FileInfo::size(_path); }

        /** @brief Returns the type of the target at the path.

            Symbolic links are followed.
        */
        Type type() const
        { return FileInfo::type(_path); }

        /** @brief Returns true if the path itself refers to a symbolic link.

            The target of the link is not followed.
        */
        bool isLink() const
        { return FileInfo::isLink(_path); }

        //! @brief Returns true if a file or directory exists at the path.
        bool exists() const
        { return FileInfo::exists(_path); }

        //! @brief Returns the time when last modified.
        DateTime lastModified() const
        { return FileInfo::lastModified(_path); }

        //! @brief Returns the file permissions.
        Perms permissions() const
        { return FileInfo::permissions(_path); }

    public:
        /** @brief Returns the type of the target at \a path.

            Symbolic links are followed.
        */
        static Type type(const Path& path);

        /** @brief Returns true if \a path itself refers to a symbolic link.

            The target of the link is not followed.
        */
        static bool isLink(const Path& path);

        //! @brief Returns the size of the file in bytes.
        static Pt::uint64_t size(const Path& path);

        //! @brief Returns the time when last modified.
        static DateTime lastModified(const Path& path);

        //! @brief Returns the permissions of the file at the \a path.
        static Perms permissions(const Path& path);

        /** @brief Sets the permissions of the file at the \a path.

            The \a opts parameter controls how the permissions are applied.
            Use PermReplace to set permissions exactly, PermAdd to add bits,
            or PermRemove to remove bits. Combine with PermNoFollow using
            bitwise OR to act on the symbolic link itself.
        */
        static void permissions(const Path& path, Perms prms,
                                PermOptions opts = PermReplace);

        //! @brief Returns true if a file or directory exists at the \a path.
        static bool exists(const Path& path)
        { return type(path) != Invalid; }

        //! @brief Creates a new file.
        static void createFile(const Path& path);

        //! @brief Creates a symbolic link at \a link pointing to \a target.
        static void createSymlink(const Path& target, const Path& link);

        //! @brief Creates a hard link at \a link pointing to \a target.
        static void createHardlink(const Path& target, const Path& link);

        //! @brief Creates a new directory.
        static void createDirectory(const Path& path);

        //! @brief Creates a new directory.
        static void createDirectories(const Path& path);

        //! @brief Resizes a file.
        static void resize(const Path& path, Pt::uint64_t n);

        //! @brief Removes a file or directory.
        static void remove(const Path& path);

        //! @brief Removes a directory and its contents.
        static void removeAll(const Pt::System::Path& path);

        //! @brief Moves a file or directory.
        static void move(const Path& path, const Path& to);

    public:
        //! @internal
        void setPath(const Path& dir, const char* name)
        {
            _path = dir;
            _path /= name;
        }

        //! @internal
        void setPath(const Path& dir, const Pt::String& name)
        {
            _path = dir;
            _path /= name;
        }

        //! @internal
        void setFileName(const char* name)
        { _path.setFileName(name); }

        //! @internal
        void setFileName(const Pt::String& name)
        { _path.setFileName(name); }

    private:
        Path _path;
};


/** @brief Bitwise OR for %FileInfo permission flags.

    @related FileInfo
*/
inline FileInfo::Perms operator|(FileInfo::Perms a, FileInfo::Perms b)
{
    return static_cast<FileInfo::Perms>(static_cast<int>(a) | static_cast<int>(b));
}

/** @brief Bitwise AND for %FileInfo permission flags.

    @related FileInfo
*/
inline FileInfo::Perms operator&(FileInfo::Perms a, FileInfo::Perms b)
{
    return static_cast<FileInfo::Perms>(static_cast<int>(a) & static_cast<int>(b));
}

/** @brief Bitwise XOR for %FileInfo permission flags.

    @related FileInfo
*/
inline FileInfo::Perms operator^(FileInfo::Perms a, FileInfo::Perms b)
{
    return static_cast<FileInfo::Perms>(static_cast<int>(a) ^ static_cast<int>(b));
}

/** @brief Bitwise NOT for %FileInfo permission flags.

    @related FileInfo
*/
inline FileInfo::Perms operator~(FileInfo::Perms a)
{
    return static_cast<FileInfo::Perms>(~static_cast<int>(a));
}

/** @brief Bitwise OR assignment for %FileInfo permission flags.

    @related FileInfo
*/
inline FileInfo::Perms& operator|=(FileInfo::Perms& a, FileInfo::Perms b)
{
    a = a | b;
    return a;
}

/** @brief Bitwise AND assignment for %FileInfo permission flags.

    @related FileInfo
*/
inline FileInfo::Perms& operator&=(FileInfo::Perms& a, FileInfo::Perms b)
{
    a = a & b;
    return a;
}

/** @brief Bitwise OR for %FileInfo permission options.

    @related FileInfo
*/
inline FileInfo::PermOptions operator|(FileInfo::PermOptions a, FileInfo::PermOptions b)
{
    return static_cast<FileInfo::PermOptions>(static_cast<int>(a) | static_cast<int>(b));
}


/** @brief Compare two %FileInfo objects.

    @related FileInfo
*/
inline bool operator<(const FileInfo& a, const FileInfo& b)
{
    return a.path() < b.path();
}

/** @brief Compare two %FileInfo objects.

    @related FileInfo
*/
inline bool operator==(const FileInfo& a, const FileInfo& b)
{
    return a.path() == b.path();
}

/** @brief Compare two %FileInfo objects.

    @related FileInfo
*/
inline bool operator!=(const FileInfo& a, const FileInfo& b)
{
    return !(a == b);
}

} // namespace System

} // namespace Pt

#endif // Pt_System_FileInfo_h
