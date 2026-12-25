#pragma once
// Included after Settings.cpp: use the same validated catalog and persistence.
#pragma comment(linker, "/EXPORT:RMG_WogifyMenuRead=_RMG_WogifyMenuRead@12")
WOG_EXPORT(RMG_WogifyMenuRead, (int index, wogification_menu::Entry *entry, int size))
{
    using namespace wogification;
    const auto &catalog=Objects();
    if(!entry||size!=sizeof(*entry)||index<0||index>=static_cast<int>(catalog.size()))return 0;
    const auto &o=catalog[index];*entry={};
    strncpy_s(entry->name,o.name.c_str(),_TRUNCATE);strncpy_s(entry->category,o.category.c_str(),_TRUNCATE);
    entry->type=o.type;entry->subtype=o.subtype;
    for(int k=0;k<2;++k){entry->participates[k]=Participates(o,static_cast<Kind>(k))&&Available(o);entry->enabled[k]=o.current[k][Enabled];}
    return 1;
}
catch(...){return 0;}
#pragma comment(linker, "/EXPORT:RMG_WogifyMenuCompatible=_RMG_WogifyMenuCompatible@8")
WOG_EXPORT(RMG_WogifyMenuCompatible, (int source, int target))
{
    using namespace wogification;
    const auto &catalog=Objects();
    if(source<0||target<0||source>=static_cast<int>(catalog.size())||target>=static_cast<int>(catalog.size())||source==target)return 0;
    const auto &a=catalog[source], &b=catalog[target];
    if(!Participates(a,Source)||!Participates(b,Target)||!Available(a)||!Available(b))return 0;
    if(!(a.current[Source][Levels]&b.current[Target][Levels])||!(a.current[Source][MapKinds]&b.current[Target][MapKinds]))return 0;
    if(a.current[Source][Rate]==0||b.current[Target][Rate]==0||b.current[Target][Limit]==0)return 0;
    const int only=a.current[Source][Distance];
    for(int group:a.sourceGroups)if((only<0||only==group)&&std::find(b.targetGroups.begin(),b.targetGroups.end(),group)!=b.targetGroups.end())return 1;
    return 0;
}
catch(...){return 0;}
#pragma comment(linker, "/EXPORT:RMG_WogifyMenuSave=_RMG_WogifyMenuSave@8")
WOG_EXPORT(RMG_WogifyMenuSave, (const int *enabled, int count))
{
    using namespace wogification;auto draft=Current();
    if(!enabled||count!=static_cast<int>(draft.size()*2))return 0;
    for(size_t i=0;i<draft.size();++i)for(int k=0;k<2;++k)
    {int value=enabled[i*2+k];if(value<0||value>1)return 0;draft[i][k][Enabled]=value;}
    return SaveCurrent(draft)?1:0;
}
catch(...){return 0;}
