// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////

#include <array>
#include <utility>

#include <string.h>
#include <unistd.h>

#include <gtest/gtest.h>

#include <Kernel/FSDrivers/VirtualFSBase.h>
#include <Kernel/KProcess.h>
#include <Kernel/KThreadWaitNode.h>
#include <Kernel/VFS/FileIO.h>
#include <Kernel/VFS/KFIFOInode.h>
#include <Kernel/VFS/KFileHandle.h>
#include <Kernel/VFS/KPipeFilesystem.h>

namespace kernel
{

TEST(FileAccessCredentials, UsesOwnerThenPrimaryOrSupplementaryGroupThenOtherPermissions)
{
    KFileAccessCredentials credentials;
    credentials.UserID = 1001;
    credentials.GroupID = 2001;
    credentials.GroupCount = 1;
    credentials.Groups[0] = 3001;

    struct stat fileStats = {};
    fileStats.st_uid = 1001;
    fileStats.st_gid = 3001;
    fileStats.st_mode = S_IFREG | S_IRGRP | S_IWOTH;
    EXPECT_FALSE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, R_OK));
    EXPECT_FALSE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, W_OK));
    EXPECT_TRUE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, F_OK));

    fileStats.st_uid = 1002;
    EXPECT_TRUE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, R_OK));
    EXPECT_FALSE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, W_OK));
    EXPECT_FALSE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, R_OK | W_OK));

    fileStats.st_gid = 2001;
    EXPECT_TRUE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, R_OK));
    EXPECT_FALSE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, W_OK));

    fileStats.st_gid = 4001;
    EXPECT_FALSE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, R_OK));
    EXPECT_TRUE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, W_OK));

    fileStats.st_uid = 1001;
    fileStats.st_mode |= S_IRUSR | S_IWUSR;
    EXPECT_TRUE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, R_OK | W_OK));
}

TEST(FileAccessCredentials, RootUserIDDoesNotImplicitlyOverridePermissions)
{
    const KFileAccessCredentials credentials;
    struct stat fileStats = {};
    fileStats.st_mode = S_IFREG;
    EXPECT_FALSE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, R_OK));
    EXPECT_FALSE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, W_OK));
    EXPECT_FALSE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, X_OK));
    EXPECT_TRUE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, F_OK));
}

TEST(FileAccessCredentials, PermissionOverrideStillNeedsAnExecuteBitForRegularFiles)
{
    KFileAccessCredentials credentials;
    credentials.UserID = 1001;
    credentials.CanOverridePermissions = true;
    struct stat fileStats = {};
    fileStats.st_mode = S_IFREG;
    EXPECT_TRUE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, R_OK | W_OK));
    EXPECT_FALSE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, X_OK));
    fileStats.st_mode |= S_IXOTH;
    EXPECT_TRUE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, R_OK | W_OK | X_OK));
    fileStats.st_mode = S_IFDIR;
    EXPECT_TRUE(credentials.HasAccess(fileStats.st_mode, fileStats.st_uid, fileStats.st_gid, X_OK));
}

class FileAccessFilesystem : public KVirtualFilesystemBase
{
public:
    virtual KFileCreateResult CreateFile(Ptr<KFSVolume> volume, Ptr<KInode> parent, const char* name, int nameLength, int openFlags, int permission) override
    {
        m_CreateCount++;
        const Ptr<KVirtualFSBaseInode> directory = ptr_static_cast<KVirtualFSBaseInode>(parent);
        directory->m_Children[PString(name, nameLength)] = m_CreateResult.Inode;
        return m_CreateResult;
    }

    virtual Ptr<KFileNode> OpenFile(Ptr<KFSVolume> volume, Ptr<KInode> inode, int openFlags, bool newlyCreated) override
    {
        m_OpenCount++;
        m_LastOpenWasCreated = newlyCreated;
        if ((openFlags & O_TRUNC) != 0) {
            ptr_static_cast<KVirtualFSBaseInode>(inode)->m_FileData.clear();
        }
        return KFilesystemFileOps::OpenFile(volume, inode, openFlags, newlyCreated);
    }

    KFileCreateResult   m_CreateResult{};
    size_t              m_CreateCount           = 0;
    size_t              m_OpenCount             = 0;
    bool                m_LastOpenWasCreated    = false;
};

class FileAccessTest : public ::testing::Test
{
protected:
    virtual void SetUp() override
    {
        m_Filesystem = ptr_new<FileAccessFilesystem>();
        m_Volume = m_Filesystem->Mount(-1, "", 0, nullptr, 0);
        m_Volume->SetFlags(0);
        m_Volume->m_Filesystem = m_Filesystem;
        m_Root = ptr_static_cast<KVirtualFSBaseInode>(m_Volume->m_RootNode);
        m_Nodes.push_back(m_Root);
        m_DirectoryFD = kopen_from_inode_trw(m_Root, O_PATH | O_DIRECTORY);
        m_Credentials.UserID = 1001;
        m_Credentials.GroupID = 2001;
    }

    virtual void TearDown() override
    {
        if (m_DirectoryFD >= 0) {
            EXPECT_EQ(kclose(m_DirectoryFD), PErrorCode::Success);
        }
        for (const Ptr<KInode>& inode : m_Nodes) {
            inode->Detach();
        }
        m_Volume->m_RootNode = nullptr;
        m_Root = nullptr;
        m_Nodes.clear();
        m_Volume = nullptr;
        m_Filesystem = nullptr;
    }

    Ptr<KVirtualFSBaseInode> AddNode(Ptr<KVirtualFSBaseInode> parent, const char* name, mode_t mode)
    {
        const Ptr<KVirtualFSBaseInode> inode = ptr_new<KVirtualFSBaseInode>(
            m_Filesystem,
            m_Volume,
            ptr_raw_pointer_cast(parent),
            ptr_raw_pointer_cast(m_Filesystem),
            mode);
        m_Nodes.push_back(inode);
        parent->m_Children[name] = inode;
        return inode;
    }

    PErrorCode ResolveError(const char* path, bool followSymlinks = true)
    {
        try
        {
            KLocateFlags flags = KLocateFlag::CrossMount;
            if (followSymlinks) {
                flags.SetFlag(KLocateFlag::FollowSymlinks);
            }
            klocate_inode_by_path_trw(flags, m_Root, path, strlen(path), &m_Credentials);
            return PErrorCode::Success;
        }
        PERROR_CATCH_RET_CODE;
    }

    PErrorCode AccessError(const char* path, int mode, int flags = 0)
    {
        try
        {
            kfaccessat_trw(m_DirectoryFD, path, mode, flags);
            return PErrorCode::Success;
        }
        PERROR_CATCH_RET_CODE;
    }

    PErrorCode OpenError(const char* path, int openFlags, int permission = S_IRUSR | S_IWUSR)
    {
        try
        {
            const int descriptor = kopen_trw(m_DirectoryFD, path, openFlags, permission);
            return kclose(descriptor);
        }
        PERROR_CATCH_RET_CODE;
    }

    PErrorCode OpenError(Ptr<KInode> inode, int openFlags)
    {
        try
        {
            const int descriptor = kopen_from_inode_trw(inode, openFlags);
            return kclose(descriptor);
        }
        PERROR_CATCH_RET_CODE;
    }

    PErrorCode ReopenError(int descriptor, int openFlags)
    {
        try
        {
            const int reopened = kreopen_file_trw(descriptor, openFlags);
            return kclose(reopened);
        }
        PERROR_CATCH_RET_CODE;
    }

    Ptr<FileAccessFilesystem>   m_Filesystem;
    Ptr<KFSVolume>              m_Volume;
    Ptr<KVirtualFSBaseInode>     m_Root;
    std::vector<Ptr<KInode>>     m_Nodes;
    KFileAccessCredentials      m_Credentials;
    int                         m_DirectoryFD = -1;
};

TEST_F(FileAccessTest, ChecksEveryDirectoryIncludingDotDotAndTrailingSlashes)
{
    const Ptr<KVirtualFSBaseInode> blocked = AddNode(m_Root, "blocked", S_IFDIR | S_IRWXU);
    AddNode(blocked, "file", S_IFREG | S_IRWXU | S_IRWXG | S_IRWXO);

    EXPECT_EQ(ResolveError("blocked"), PErrorCode::Success);
    EXPECT_EQ(ResolveError("blocked/file"), PErrorCode::ACCES);
    EXPECT_EQ(ResolveError("blocked/missing"), PErrorCode::ACCES);
    EXPECT_EQ(ResolveError("blocked/.."), PErrorCode::ACCES);
    EXPECT_EQ(ResolveError("blocked/"), PErrorCode::ACCES);
    EXPECT_EQ(ResolveError("blocked//"), PErrorCode::ACCES);

    blocked->m_FileMode |= S_IXOTH;
    EXPECT_EQ(ResolveError("blocked/file"), PErrorCode::Success);
    EXPECT_EQ(ResolveError("blocked/.."), PErrorCode::Success);
    EXPECT_EQ(ResolveError("blocked/"), PErrorCode::Success);
}

TEST_F(FileAccessTest, ChecksSymlinkTargetsAndSupportsNoFollow)
{
    const Ptr<KVirtualFSBaseInode> blocked = AddNode(m_Root, "blocked", S_IFDIR | S_IRWXU);
    AddNode(blocked, "file", S_IFREG | S_IROTH);
    const Ptr<KVirtualFSBaseInode> link = AddNode(m_Root, "link", S_IFLNK | S_IRWXU | S_IRWXG | S_IRWXO);
    static constexpr char TARGET[] = "blocked/file";
    link->m_FileData.assign(TARGET, TARGET + sizeof(TARGET) - 1);

    EXPECT_EQ(ResolveError("link"), PErrorCode::ACCES);
    EXPECT_EQ(ResolveError("link", false), PErrorCode::Success);
    EXPECT_EQ(AccessError("link", F_OK, AT_SYMLINK_NOFOLLOW), PErrorCode::Success);

    link->m_FileData.clear();
    EXPECT_EQ(ResolveError("link"), PErrorCode::NOENT);
}

TEST_F(FileAccessTest, AcceptsPathDescriptorsAndRejectsInvalidRequestsAndReadOnlyWrites)
{
    AddNode(m_Root, "file", S_IFREG | S_IRWXU | S_IRWXG | S_IRWXO);
    EXPECT_EQ(AccessError("file", R_OK), PErrorCode::Success);
    EXPECT_EQ(AccessError("missing", F_OK), PErrorCode::NOENT);
    EXPECT_EQ(AccessError("", F_OK), PErrorCode::NOENT);
    EXPECT_EQ(AccessError("file/", F_OK), PErrorCode::NOTDIR);
    EXPECT_EQ(AccessError("file", -1), PErrorCode::INVAL);
    EXPECT_EQ(AccessError("file", F_OK, -1), PErrorCode::INVAL);
    EXPECT_NO_THROW(kfaccessat_trw(-1234, "/", F_OK, 0));

    m_Volume->SetFlags(std::to_underlying(FSVolumeFlags::FS_IS_READONLY));
    EXPECT_EQ(AccessError("file", W_OK), PErrorCode::ROFS);
    EXPECT_EQ(AccessError("file", F_OK), PErrorCode::Success);
    EXPECT_EQ(AccessError("file", R_OK), PErrorCode::Success);
}

TEST_F(FileAccessTest, AcceptsKernelDirectoryDescriptors)
{
    AddNode(m_Root, "file", S_IFREG | S_IRUSR | S_IRGRP | S_IROTH);
    const int kernelDirectoryFD = kopen_from_inode_trw(m_Root, O_KERNEL | O_PATH | O_DIRECTORY);
    PScopeExit closeDirectory([kernelDirectoryFD]() { EXPECT_EQ(kclose(kernelDirectoryFD), PErrorCode::Success); });
    EXPECT_NO_THROW(kfaccessat_trw(kernelDirectoryFD, "file", R_OK, 0));
}

TEST_F(FileAccessTest, DistinguishesRealAndEffectiveCredentials)
{
    if (kgetuid() != 0 || kgeteuid() != 0) {
        GTEST_SKIP() << "Requires root real and effective credentials.";
    }
    AddNode(m_Root, "private", S_IFREG);
    PScopeExit restoreCredentials([]() { EXPECT_EQ(kseteuid(0), PErrorCode::Success); });
    ASSERT_EQ(kseteuid(1001), PErrorCode::Success);
    EXPECT_EQ(AccessError("private", R_OK), PErrorCode::Success);
    EXPECT_EQ(AccessError("private", R_OK, AT_EACCESS), PErrorCode::ACCES);
}

class FileOpenAccessTest : public FileAccessTest
{
protected:
    virtual void SetUp() override
    {
        FileAccessTest::SetUp();
        m_PreviousUserID = kgeteuid();
        m_PreviousGroupID = kgetegid();
        if (kgetuid() != 0 || m_PreviousUserID != 0) {
            GTEST_SKIP() << "Requires root real and effective credentials.";
        }
        ASSERT_EQ(ksetegid(2001), PErrorCode::Success);
        ASSERT_EQ(kseteuid(1001), PErrorCode::Success);
    }

    virtual void TearDown() override
    {
        EXPECT_EQ(kseteuid(m_PreviousUserID), PErrorCode::Success);
        EXPECT_EQ(ksetegid(m_PreviousGroupID), PErrorCode::Success);
        FileAccessTest::TearDown();
    }

private:
    uid_t   m_PreviousUserID    = 0;
    gid_t   m_PreviousGroupID   = 0;
};

TEST_F(FileOpenAccessTest, UsesEffectiveOwnerGroupAndOtherPermissions)
{
    const Ptr<KVirtualFSBaseInode> inode = AddNode(m_Root, "file", S_IFREG | S_IRUSR | S_IWGRP | S_IWOTH);
    EXPECT_EQ(OpenError("file", O_RDONLY), PErrorCode::ACCES);
    EXPECT_EQ(m_Filesystem->m_OpenCount, 0u);

    inode->m_UserID = 1001;
    inode->m_GroupID = 2001;
    EXPECT_EQ(OpenError("file", O_RDONLY), PErrorCode::Success);
    EXPECT_EQ(OpenError("file", O_WRONLY), PErrorCode::ACCES);
    EXPECT_EQ(OpenError("file", O_RDWR), PErrorCode::ACCES);

    struct stat fileStats = {};
    ASSERT_NO_THROW(kread_stat_trw(inode, &fileStats));
    EXPECT_EQ(fileStats.st_uid, 1001u);
    EXPECT_EQ(fileStats.st_gid, 2001u);

    inode->m_UserID = 1002;
    EXPECT_EQ(OpenError("file", O_RDONLY), PErrorCode::ACCES);
    EXPECT_EQ(OpenError("file", O_WRONLY), PErrorCode::Success);
    inode->m_GroupID = 4001;
    EXPECT_EQ(OpenError("file", O_WRONLY), PErrorCode::Success);
}

TEST_F(FileOpenAccessTest, PathOpensCheckDirectorySearchButDoNotOpenTheFinalInode)
{
    const Ptr<KVirtualFSBaseInode> blocked = AddNode(m_Root, "blocked", S_IFDIR | S_IRWXU);
    AddNode(blocked, "file", S_IFREG | S_IROTH);
    const Ptr<KVirtualFSBaseInode> inode = AddNode(m_Root, "private", S_IFREG);
    inode->m_FileData.push_back('x');
    const Ptr<KVirtualFSBaseInode>   link       = AddNode(m_Root, "link", S_IFLNK | S_IRWXU | S_IRWXG | S_IRWXO);
    static constexpr char           TARGET[]    = "blocked/file";
    link->m_FileData.assign(TARGET, TARGET + sizeof(TARGET) - 1);

    EXPECT_EQ(OpenError("blocked/file", O_RDONLY), PErrorCode::ACCES);
    EXPECT_EQ(OpenError("blocked/file", O_PATH), PErrorCode::ACCES);
    EXPECT_EQ(OpenError("link", O_RDONLY), PErrorCode::ACCES);
    EXPECT_EQ(OpenError("link", O_PATH), PErrorCode::ACCES);
    EXPECT_EQ(OpenError("link", O_PATH | O_NOFOLLOW), PErrorCode::Success);
    EXPECT_EQ(OpenError("private", O_PATH | O_CREAT | O_EXCL | O_TRUNC | O_WRONLY), PErrorCode::Success);
    EXPECT_EQ(OpenError("missing", O_PATH | O_CREAT), PErrorCode::NOENT);
    EXPECT_EQ(m_Filesystem->m_CreateCount, 0u);
    EXPECT_EQ(m_Filesystem->m_OpenCount, 0u);
    ASSERT_EQ(inode->m_FileData.size(), 1u);
    EXPECT_EQ(inode->m_FileData[0], 'x');
}

TEST_F(FileOpenAccessTest, InodeAndReopenOperationsCheckPermissionsIncludingKernelDescriptors)
{
    const Ptr<KVirtualFSBaseInode>   inode      = AddNode(m_Root, "private", S_IFREG);
    const int                       descriptor  = kopen_from_inode_trw(inode, O_PATH);
    PScopeExit                      closeDescriptor([descriptor]() { EXPECT_EQ(kclose(descriptor), PErrorCode::Success); });

    EXPECT_EQ(OpenError(inode, O_RDONLY), PErrorCode::ACCES);
    EXPECT_EQ(OpenError(inode, O_RDONLY | O_KERNEL), PErrorCode::ACCES);
    EXPECT_EQ(ReopenError(descriptor, O_WRONLY), PErrorCode::ACCES);
    EXPECT_EQ(ReopenError(descriptor, O_RDONLY | O_KERNEL), PErrorCode::ACCES);
    EXPECT_EQ(ReopenError(descriptor, O_PATH | O_KERNEL), PErrorCode::Success);
    EXPECT_EQ(m_Filesystem->m_OpenCount, 0u);

    inode->m_FileMode |= S_IROTH;
    EXPECT_EQ(ReopenError(descriptor, O_RDONLY), PErrorCode::Success);
}

TEST_F(FileOpenAccessTest, CreationRequiresParentWriteAccessOnlyForMissingFiles)
{
    AddNode(m_Root, "existing", S_IFREG | S_IROTH);
    m_Root->m_FileMode = S_IFDIR | S_IXOTH;
    EXPECT_EQ(OpenError("existing", O_CREAT | O_RDONLY), PErrorCode::Success);
    EXPECT_EQ(OpenError("missing", O_CREAT | O_RDONLY), PErrorCode::ACCES);
    EXPECT_EQ(m_Filesystem->m_CreateCount, 0u);
}

TEST_F(FileOpenAccessTest, AuthorizesExistingFileReturnedByCreateBeforeOpeningOrTruncating)
{
    const Ptr<KVirtualFSBaseInode> inode = AddNode(m_Root, "raced", S_IFREG | S_IRUSR);
    m_Root->m_Children.erase("raced");
    inode->m_UserID = 1001;
    inode->m_FileData.push_back('x');
    m_Filesystem->m_CreateResult = {inode, false};

    EXPECT_EQ(OpenError("raced", O_CREAT | O_WRONLY | O_TRUNC), PErrorCode::ACCES);
    m_Root->m_Children.erase("raced");
    EXPECT_EQ(OpenError("raced", O_CREAT | O_EXCL | O_WRONLY), PErrorCode::EXIST);
    EXPECT_EQ(m_Filesystem->m_CreateCount, 2u);
    EXPECT_EQ(m_Filesystem->m_OpenCount, 0u);
    ASSERT_EQ(inode->m_FileData.size(), 1u);
    EXPECT_EQ(inode->m_FileData[0], 'x');
    EXPECT_EQ(inode->m_UserID, 1001u);
}

TEST_F(FileOpenAccessTest, NewlyCreatedFileOpensBeforeItsPermissionsRestrictLaterOpens)
{
    const Ptr<KVirtualFSBaseInode> inode = AddNode(m_Root, "created", S_IFREG | S_IRUSR);
    m_Root->m_Children.erase("created");
    inode->m_UserID = 1001;
    m_Filesystem->m_CreateResult = {inode, true};

    EXPECT_EQ(OpenError("created", O_CREAT | O_WRONLY, S_IRUSR), PErrorCode::Success);
    EXPECT_EQ(m_Filesystem->m_CreateCount, 1u);
    EXPECT_EQ(m_Filesystem->m_OpenCount, 1u);
    EXPECT_TRUE(m_Filesystem->m_LastOpenWasCreated);
    EXPECT_EQ(OpenError("created", O_WRONLY), PErrorCode::ACCES);
    EXPECT_EQ(OpenError("created", O_RDONLY), PErrorCode::Success);
    EXPECT_FALSE(m_Filesystem->m_LastOpenWasCreated);
}

TEST_F(FileOpenAccessTest, RejectsInvalidAccessModesAndReadOnlyTruncationBeforeOpening)
{
    const Ptr<KVirtualFSBaseInode> inode = AddNode(m_Root, "file", S_IFREG | S_IROTH | S_IWOTH);
    inode->m_FileData.push_back('x');

    EXPECT_EQ(OpenError("file", O_ACCMODE), PErrorCode::INVAL);
    EXPECT_EQ(OpenError(inode, O_ACCMODE), PErrorCode::INVAL);
    EXPECT_EQ(OpenError("file", O_RDONLY | O_TRUNC), PErrorCode::PERM);
    EXPECT_EQ(OpenError(inode, O_RDONLY | O_TRUNC), PErrorCode::PERM);
    EXPECT_EQ(m_Filesystem->m_OpenCount, 0u);
    EXPECT_EQ(inode->m_FileData.size(), 1u);
}

TEST_F(FileOpenAccessTest, ChecksFIFOAccessBeforeEndpointAvailabilityAndAllowsPathHandles)
{
    ASSERT_NO_THROW(kmake_fifo_trw(KLocateFlag::None, m_DirectoryFD, "fifo", S_IRUSR));
    const Ptr<KFIFOInode> inode = ptr_static_cast<KFIFOInode>(m_Root->m_Children.at("fifo"));
    m_Nodes.push_back(inode);

    struct stat fileStats = {};
    ASSERT_NO_THROW(kread_stat_trw(inode, &fileStats));
    EXPECT_EQ(fileStats.st_uid, 1001u);
    EXPECT_EQ(fileStats.st_gid, 2001u);
    EXPECT_EQ(OpenError("fifo", O_WRONLY | O_NONBLOCK), PErrorCode::ACCES);
    EXPECT_EQ(OpenError("fifo", O_RDONLY | O_NONBLOCK), PErrorCode::Success);
    inode->m_FileMode &= ~(S_IRWXU | S_IRWXG | S_IRWXO);
    EXPECT_EQ(OpenError("fifo", O_RDONLY | O_NONBLOCK), PErrorCode::ACCES);
    EXPECT_EQ(OpenError("fifo", O_PATH), PErrorCode::Success);
    EXPECT_EQ(inode->m_ReaderCount, 0u);
    EXPECT_EQ(inode->m_WriterCount, 0u);
}

TEST_F(FileOpenAccessTest, ReadOnlyVolumeBlocksRegularFileWritesButAllowsFIFOAndDeviceOpens)
{
    AddNode(m_Root, "file", S_IFREG | S_IROTH | S_IWOTH);
    AddNode(m_Root, "device", S_IFCHR | S_IWOTH);
    ASSERT_NO_THROW(kmake_fifo_trw(KLocateFlag::None, m_DirectoryFD, "fifo", S_IRUSR | S_IWUSR));
    m_Nodes.push_back(m_Root->m_Children.at("fifo"));
    m_Volume->SetFlags(std::to_underlying(FSVolumeFlags::FS_IS_READONLY));

    EXPECT_EQ(OpenError("file", O_WRONLY), PErrorCode::ROFS);
    EXPECT_EQ(OpenError("file", O_RDONLY), PErrorCode::Success);
    EXPECT_EQ(OpenError("fifo", O_RDWR | O_NONBLOCK), PErrorCode::Success);
    EXPECT_EQ(OpenError("device", O_WRONLY), PErrorCode::Success);
}

TEST_F(FileOpenAccessTest, AnonymousPipesUseEffectiveCreatorOwnership)
{
    int descriptors[2];
    ASSERT_NO_THROW(kpipe_trw(descriptors));
    PScopeExit closeDescriptors([&descriptors]()
    {
        EXPECT_EQ(kclose(descriptors[0]), PErrorCode::Success);
        EXPECT_EQ(kclose(descriptors[1]), PErrorCode::Success);
    });

    for (int descriptor : descriptors)
    {
        struct stat fileStats = {};
        ASSERT_NO_THROW(kread_stat_trw(descriptor, &fileStats));
        EXPECT_EQ(fileStats.st_uid, 1001u);
        EXPECT_EQ(fileStats.st_gid, 2001u);
        EXPECT_TRUE(S_ISFIFO(fileStats.st_mode));
    }
    ASSERT_EQ(kwrite_trw(descriptors[1], "p", 1), 1u);
    char value = 0;
    EXPECT_EQ(kread_trw(descriptors[0], &value, 1), 1u);
    EXPECT_EQ(value, 'p');
}

TEST_F(FileOpenAccessTest, AnonymousPipeWriteListenersWaitForPipeBufCapacity)
{
    int descriptors[2];
    ASSERT_NO_THROW(kpipe_trw(descriptors));
    PScopeExit closeDescriptors([&descriptors]()
    {
        EXPECT_EQ(kclose(descriptors[0]), PErrorCode::Success);
        EXPECT_EQ(kclose(descriptors[1]), PErrorCode::Success);
    });

    std::array<char, PIPE_BUF> buffer = {};
    ASSERT_EQ(kwrite_trw(descriptors[1], buffer.data(), buffer.size()), buffer.size());
    const Ptr<KFIFOInode> inode = ptr_static_cast<KFIFOInode>(kget_file_node_trw(descriptors[1])->GetInode());

    KThreadWaitNode listener;
    PScopeExit      detachListener([&listener]() { listener.Detatch(); });
    ASSERT_TRUE(inode->AddListener(&listener, ObjectWaitMode::Write));
    ASSERT_NE(listener.GetList(), nullptr);

    ASSERT_EQ(kread_trw(descriptors[0], buffer.data(), 1), 1u);
    EXPECT_NE(listener.GetList(), nullptr);
    ASSERT_EQ(kread_trw(descriptors[0], buffer.data(), buffer.size()), buffer.size() - 1);
    EXPECT_EQ(listener.GetList(), nullptr);
    EXPECT_FALSE(inode->AddListener(&listener, ObjectWaitMode::Write));
}

TEST_F(FileOpenAccessTest, NonrootUsersCanCreateAndOpenBothPrivatePTYEndpoints)
{
    static constexpr char   MASTER_PATH[]   = "/dev/pty/master/file_open_access_test";
    static constexpr char   SLAVE_PATH[]    = "/dev/pty/slave/file_open_access_test";
    const int               master          = kopen_trw(MASTER_PATH, O_CREAT | O_EXCL | O_RDWR | O_NOCTTY, S_IRUSR | S_IWUSR);
    PScopeExit              removeEndpoints([]()
    {
        EXPECT_NO_THROW(kunlink_trw(KLocateFlag::None, MASTER_PATH));
        EXPECT_NO_THROW(kunlink_trw(KLocateFlag::None, SLAVE_PATH));
    });

    PScopeExit  closeMaster([master]() { EXPECT_EQ(kclose(master), PErrorCode::Success); });
    const int   slave = kopen_trw(SLAVE_PATH, O_RDWR | O_NOCTTY);
    PScopeExit  closeSlave([slave]() { EXPECT_EQ(kclose(slave), PErrorCode::Success); });

    for (int descriptor : {master, slave})
    {
        struct stat fileStats = {};
        ASSERT_NO_THROW(kread_stat_trw(descriptor, &fileStats));
        EXPECT_EQ(fileStats.st_uid, 1001u);
        EXPECT_EQ(fileStats.st_gid, 2001u);
        EXPECT_EQ(fileStats.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO), S_IRUSR | S_IWUSR);
    }
}

} // namespace kernel
