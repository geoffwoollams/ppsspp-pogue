#include "assets.h"

#include "Common/File/VFS/VFS.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>

// From the list CMakeLists.txt makes: a name, where it starts and where it ends for each, and an empty name at the end
extern "C" {
struct Asset
{
  const char* name;
  const uint8_t *data, *end;
};
extern const Asset pogue_assets[];
}

namespace pogue {

namespace {

const Asset* Find(std::string_view name)
{
  while (!name.empty() && name[0] == '/') name.remove_prefix(1);
  for (const Asset* each = pogue_assets; each->name; ++each)
    if (name == each->name) return each;
  return nullptr;
}

struct Reference : VFSFileReference
{
  const Asset* asset;
};
struct Opened : VFSOpenFile
{
  const Asset* asset;
  size_t at = 0;
};

class Assets : public VFSBackend
{
public:
  uint8_t* ReadFile(std::string_view path, size_t* size) override
  {
    const Asset* asset = Find(path);
    if (!asset) return nullptr;
    *size = size_t(asset->end - asset->data);
    uint8_t* copy = new uint8_t[*size + 1];
    std::memcpy(copy, asset->data, *size);
    copy[*size] = 0; // some are read as text
    return copy;
  }
  VFSFileReference* GetFile(std::string_view path) override
  {
    const Asset* asset = Find(path);
    if (!asset) return nullptr;
    Reference* file = new Reference;
    file->asset = asset;
    return file;
  }
  bool GetFileInfo(VFSFileReference* file, ::File::FileInfo* info) override { return Describe(static_cast<Reference*>(file)->asset, info); }
  void ReleaseFile(VFSFileReference* file) override { delete file; }
  VFSOpenFile* OpenFileForRead(VFSFileReference* file, size_t* size) override
  {
    Opened* opened = new Opened;
    opened->asset = static_cast<Reference*>(file)->asset;
    *size = size_t(opened->asset->end - opened->asset->data);
    return opened;
  }
  void Rewind(VFSOpenFile* file) override { static_cast<Opened*>(file)->at = 0; }
  size_t Read(VFSOpenFile* file, void* buffer, size_t length) override
  {
    Opened& opened = *static_cast<Opened*>(file);
    length = std::min(length, size_t(opened.asset->end - opened.asset->data) - opened.at);
    std::memcpy(buffer, opened.asset->data + opened.at, length);
    opened.at += length;
    return length;
  }
  void CloseFile(VFSOpenFile* file) override { delete file; }
  bool GetFileInfo(std::string_view path, ::File::FileInfo* info) override
  {
    const Asset* asset = Find(path);
    return asset && Describe(asset, info);
  }
  bool GetFileListing(std::string_view, std::vector<::File::FileInfo>*, const char*) override { return false; }
  std::string toString() const override { return "the files in this program"; }

private:
  static bool Describe(const Asset* asset, ::File::FileInfo* info)
  {
    info->name = asset->name;
    info->exists = true;
    info->isDirectory = false;
    info->isWritable = false;
    info->size = uint64_t(asset->end - asset->data);
    return true;
  }
};

} // namespace

void MountAssets() { g_VFS.Register("", new Assets); }

} // namespace pogue
