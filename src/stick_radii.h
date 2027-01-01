#pragma once

constexpr int minRadius=0, minActiveRadius=5, maxRadius=5000;
bool validRadius(int value){return value==0 || (value>=minActiveRadius && value<=maxRadius);}

// Stick IDs are only unique within a group on the current site.
struct StickRadii {
    Radii defaults=defaultRadii;
    std::optional<Radii> lastApplied;
    bool showOnPlacement=false;
    unsigned hiddenGroups=0;
    std::array<std::unordered_map<unsigned,Radii>,8> overrides;
    std::array<std::unordered_set<unsigned>,8> visibleSticks;

    Radii get(unsigned group,unsigned id) const {
        const auto& entries=overrides[group];
        const auto entry=entries.find(id);
        return entry==entries.end() ? defaults : entry->second;
    }

    void set(unsigned group,unsigned id,Radii radii){
        overrides[group].insert_or_assign(id,radii);
    }

    Radii startingRadii(unsigned group,unsigned id) const {
        const auto& entries=overrides[group];
        const auto entry=entries.find(id);
        return entry==entries.end() ? lastApplied.value_or(defaults) : entry->second;
    }

    void initializePlacement(unsigned group,unsigned id){
        overrides[group].try_emplace(id,lastApplied.value_or(defaults));
        setVisible(group,id,showOnPlacement);
    }

    bool toggle(unsigned group,unsigned id){
        showOnPlacement=!visible(group,id);
        overrides[group].try_emplace(id,showOnPlacement ? lastApplied.value_or(defaults) : defaults);
        setVisible(group,id,showOnPlacement);
        return showOnPlacement;
    }

    void setGroup(unsigned group,const Group& sticks,Radii radii){
        for(unsigned i=0;i<sticks.count;++i) set(group,sticks.rows[i].id,radii);
    }

    bool visible(unsigned group,unsigned id) const {
        return visibleSticks[group].contains(id);
    }

    void setVisible(unsigned group,unsigned id,bool visible){
        if(visible) visibleSticks[group].insert(id);
        else visibleSticks[group].erase(id);
    }

    void clear(){
        hiddenGroups=0;
        for(auto& entries:overrides) entries.clear();
        for(auto& ids:visibleSticks) ids.clear();
    }

    void prune(const Survey& view){
        for(unsigned group=0;group<overrides.size();++group){
            const auto& sticks=view.groups[group];
            const auto gone=[&](unsigned id){
                return std::none_of(sticks.rows,sticks.rows+sticks.count,[&](const Row& row){
                    return row.id==id;
                });
            };
            std::erase_if(overrides[group],[&](const auto& entry){return gone(entry.first);});
            std::erase_if(visibleSticks[group],gone);
        }
    }
};
