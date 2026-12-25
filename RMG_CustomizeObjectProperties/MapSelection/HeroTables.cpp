#include "../pch.h"
#include "../../headers/EraPluginsAPI/HeroSelectionAPI.hpp"
namespace
{
hero_selection::GetTables provider=nullptr;
bool resolving=false;
}
#pragma comment(linker,"/EXPORT:RMG_RegisterHeroTablesProvider=_RMG_RegisterHeroTablesProvider@4")
extern "C" BOOL __stdcall RMG_RegisterHeroTablesProvider(hero_selection::GetTables source)
{
    if(resolving)return FALSE;
    provider=source;return TRUE;
}
#pragma comment(linker,"/EXPORT:RMG_GetHeroTables=_RMG_GetHeroTables@8")
extern "C" BOOL __stdcall RMG_GetHeroTables(hero_selection::Tables *out,int size)
{
    if(!out||size!=sizeof(*out)||resolving)return FALSE;
    *out={};
    struct Guard{Guard(){resolving=true;}~Guard(){resolving=false;}}guard;
    try
    {
        if(provider){if(!provider(out,size)){*out={};return FALSE;}}
        else *out=hero_selection::NativeTables();
        if(!hero_selection::Valid(*out)){*out={};return FALSE;}
        return TRUE;
    }
    catch(...){*out={};return FALSE;}
}
