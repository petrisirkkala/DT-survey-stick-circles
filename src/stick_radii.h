#pragma once

// Stick IDs are only unique within a group on the current site.
struct StickRadii {
    Radii defaults=defaultRadii;
    std::array<std::unordered_map<unsigned,Radii>,8> overrides;

    Radii get(unsigned group,unsigned id) const {
        const auto& entries=overrides[group];
        const auto entry=entries.find(id);
        return entry==entries.end() ? defaults : entry->second;
    }

    void set(unsigned group,unsigned id,Radii radii){
        if(radii==defaults) overrides[group].erase(id);
        else overrides[group].insert_or_assign(id,radii);
    }

    void setGroup(unsigned group,const Group& sticks,Radii radii){
        for(unsigned i=0;i<sticks.count;++i) set(group,sticks.rows[i].id,radii);
    }

    void clear(){
        for(auto& entries:overrides) entries.clear();
    }

    void prune(const Survey& view){
        for(unsigned group=0;group<overrides.size();++group){
            const auto& sticks=view.groups[group];
            std::erase_if(overrides[group],[&](const auto& entry){
                return std::none_of(sticks.rows,sticks.rows+sticks.count,[&](const Row& row){
                    return row.id==entry.first;
                });
            });
        }
    }
};
