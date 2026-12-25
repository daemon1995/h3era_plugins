#pragma once
// Version 1, Win32 stdcall. All buffers remain caller-owned; no STL crosses DLLs.
namespace wogification_menu
{
struct Entry
{
    char name[256], category[128];
    int type, subtype, participates[2], enabled[2];
};
using Read = int (__stdcall *)(int index, Entry *entry, int size);
using Compatible = int (__stdcall *)(int source, int target);
using Save = int (__stdcall *)(const int *enabled, int count);
// Returns a newly allocated native H3LoadedPcx16; caller destroys it.
using Picture = void *(__stdcall *)(int type, int subtype);
}
