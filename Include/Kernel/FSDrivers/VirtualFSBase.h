// This file is part of PadOS.
//
// Copyright (c) 2026 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 29.01.2026 23:00

#pragma once

#include <map>

#include <Kernel/FSDrivers/KVirtualFSFIFOFileOps.h>
#include <Kernel/VFS/KInode.h>
#include <Kernel/VFS/KFilesystem.h>
#include <Utils/String.h>
#include <Kernel/KMutex.h>
#include <Kernel/VFS/KFileHandle.h>
#include <Kernel/VFS/KFSVolume.h>

namespace kernel
{

class KVirtualFSVolume : public KFSVolume
{
public:
    KVirtualFSVolume(fs_id volumeID, const PString& devicePath);

    mutable KMutex m_Mutex;
};

class KVirtualFSBaseInode : public KInode
{
public:
    KVirtualFSBaseInode(Ptr<KFilesystem> filesystem, Ptr<KFSVolume> volume, KVirtualFSBaseInode* parent, KFilesystemFileOps* fileOps, mode_t fileMode);

    KVirtualFSBaseInode* m_Parent = nullptr;
	std::map<PString, Ptr<KInode>>  m_Children;
    std::vector<uint8_t>            m_FileData;
};

struct KVirtualFSBaseDirectoryNode : public KDirectoryNode
{
	inline KVirtualFSBaseDirectoryNode(int openFlags) : KDirectoryNode(openFlags) {}

	size_t    m_CurrentIndex = 0;
};

class KVirtualFilesystemBase : public KFilesystem, public KFilesystemFileOps
{
public:
	KVirtualFilesystemBase();
	virtual Ptr<KFSVolume>      Mount(fs_id volumeID, const char* devicePath, uint32_t flags, const char* args, size_t argLength) override;
    void                        DoMount(Ptr<KVirtualFSVolume> volume, uint32_t flags, const char* args, size_t argLength);
    virtual Ptr<KInode>         LocateInode(Ptr<KFSVolume> volume, Ptr<KInode> parent, const char* name, int nameLength) override;

	virtual Ptr<KDirectoryNode> OpenDirectory(Ptr<KFSVolume> volume, Ptr<KInode> node, int openFlags) override;
	virtual void                CloseDirectory(Ptr<KFSVolume> volume, Ptr<KDirectoryNode> directory) override;

	virtual size_t              ReadDirectory(Ptr<KFSVolume> volume, Ptr<KDirectoryNode> directory, void* buffer, size_t bufferSize) override;
	virtual void                RewindDirectory(Ptr<KFSVolume> volume, Ptr<KDirectoryNode> dirNode) override;

    virtual KFileCreateResult   CreateFile(Ptr<KFSVolume> volume, Ptr<KInode> parent, const char* name, int nameLength, int openFlags, int permission) override;

    virtual void                CreateSymlink(Ptr<KFSVolume> volume, Ptr<KInode> parent, const char* name, int nameLength, const char* targetPath) override;

	virtual Ptr<KInode>         LoadInode(Ptr<KFSVolume> volume, ino_t inode) override;
	virtual void                CreateDirectory(Ptr<KFSVolume> volume, Ptr<KInode> parent, const char* name, int nameLength, int permission) override;
    virtual void                MakeFIFO(Ptr<KFSVolume> volume, Ptr<KInode> parent, const char* name, int nameLength, int permission) override;
    virtual void                Unlink(Ptr<KFSVolume> volume, Ptr<KInode> parent, const char* name, int nameLength) override;
    virtual void                RemoveDirectory(Ptr<KFSVolume> volume, Ptr<KInode> parent, const char* name, int nameLength) override;

    virtual size_t              Read(Ptr<KFileNode> file, void* buffer, size_t length, off64_t position) override;

    virtual size_t              ReadLink(Ptr<KFSVolume> volume, Ptr<KInode> inode, char* buffer, size_t bufferSize) override;

	virtual void                ReadStat(Ptr<KFSVolume> volume, Ptr<KInode> inode, struct stat* statBuf) override;
	virtual void                WriteStat(Ptr<KFSVolume> volume, Ptr<KInode> inode, const struct stat* stats, uint32_t mask) override;

	static int AllocInodeNumber();
protected:
    Ptr<KInode>                 LocateInodeInternal(Ptr<KFSVolume> volume, Ptr<KInode> parent, const char* name, int nameLength) noexcept;
    Ptr<KInode>                 FindInode(Ptr<KFSVolume> volume, Ptr<KVirtualFSBaseInode> parent, ino_t inodeNum, bool remove, Ptr<KVirtualFSBaseInode>* parentNode);
	Ptr<KVirtualFSBaseInode>    LocateParentInode(Ptr<KFSVolume> volume, Ptr<KVirtualFSBaseInode> parent, const char* path, int pathLength, bool createParents, int* nameStart);

private:
    KVirtualFSFIFOFileOps m_FIFOFileOps;
};

} // namespace kernel
