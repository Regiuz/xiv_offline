#pragma once

#include "../server/Sapphire/src/xiv_offline/OfflineGear.h"

namespace OfflineGear=Sapphire::Common::OfflineGear;

struct GearView {
    const OfflineGear::Catalogue& data;
    int job=0,level=1;
    OfflineGear::Kit starter{};
    OfflineGear::Outfit equipped{},pins{},saved{};
    std::vector<uint32_t> items;
    std::vector<OfflineGear::Kit> kits;

    explicit GearView(const OfflineGear::Catalogue& source):data(source){}
    const OfflineGear::Piece& piece(uint16_t number) const {
        return data.pieces.at(items.at(number-1));
    }
    bool fits(uint16_t number,int slot) const {
        if(!number || number>items.size())return false;
        const auto& item=piece(number);
        if(item.slot!=slot && !(slot==OfflineGear::secondRing&&item.slot==OfflineGear::ring))return false;
        if(starter[slot]==items[number-1])return true;
        return item.level<=level && (item.jobs&(1ULL<<job));
    }
    bool load(std::istream& inventory,std::istream& choices,int current,int race,int gender,int ownerLevel){
        job=current;level=std::clamp(ownerLevel,1,60);
        std::string header;
        if(inventory>>header){
            size_t count=0,records=0;
            if((header!="XIVGEAR1"&&header!="XIVGEAR2")||!(inventory>>count>>records)||
               count>OfflineGear::capacity||records>OfflineGear::capacity)return false;
            if(header=="XIVGEAR2"){
                int lastJob=0,effective=0;
                if(!(inventory>>lastJob>>effective)||effective<1||effective>60)return false;
                if(!ownerLevel&&lastJob==job)level=effective;
            }
            for(size_t i=0;i<count;++i){
                uint32_t id=0;
                if(!(inventory>>id)||!data.pieces.count(id))return false;
                items.push_back(id);
            }
            for(size_t i=0;i<records;++i){
                int j=0,slot=0;uint16_t number=0;
                if(!(inventory>>j>>slot>>number)||slot<0||slot>=14||!number||number>count)return false;
                if(j==job)saved[slot]=number;
            }
        }
        auto start=data.kits.find(data.starterKey(job,race,gender));
        if(start==data.kits.end())return false;
        starter=start->second;
        kits.push_back(starter);
        for(int tier=5;tier<=level;tier+=5){
            auto found=data.kits.find(data.tierKey(job,tier));
            if(found==data.kits.end())return false;
            kits.push_back(found->second);
        }
        if(job<1||job>=static_cast<int>(OfflineGear::Piece{}.rank.size()))return false;
        kits.push_back(OfflineGear::rewardKit(kits,items,[&](uint32_t id,bool reward){
            const auto& item=data.pieces.at(id);
            const bool usable=item.reward&&item.level<=level&&(item.jobs&(1ULL<<job));
            return std::make_pair(item.slot,reward&&!usable?0:item.rank[job]);
        }));
        pins=saved;
        resolve();
        if(choices.peek()!=std::char_traits<char>::eof()){
            OfflineGear::Choices requested;
            if(!OfflineGear::read(choices,requested))return false;
            for(size_t i=0;i<pins.size();++i)
                pins[i]=OfflineGear::findItem(items,requested[i]);
            resolve();
        }
        return true;
    }
    void resolve(){
        equipped=OfflineGear::resolve(kits,pins,
            [&](uint16_t number,int slot){return fits(number,slot);},
            [&](uint16_t number){return number&&piece(number).oneHanded;},
            [&](uint32_t id,int slot)->uint16_t{
                auto number=OfflineGear::findItem(items,{id,slot==OfflineGear::secondRing});
                if(number)return number;
                if(items.size()>=OfflineGear::capacity)return 0;
                items.push_back(id);
                return static_cast<uint16_t>(items.size());
            });
    }
    bool worn(uint16_t number) const {
        return std::find(equipped.begin(),equipped.end(),number)!=equipped.end();
    }
    std::string preferences() const {
        OfflineGear::Choices choices;
        for(size_t i=0;i<pins.size();++i)choices[i]=OfflineGear::identify(items,pins[i]);
        return OfflineGear::write(choices);
    }
    bool choose(int slot,uint16_t number){
        if(number && (!fits(number,slot) || (slot==OfflineGear::shield&&!equipped[slot])))return false;
        if(number && (slot==OfflineGear::ring||slot==OfflineGear::secondRing)){
            auto other=slot==OfflineGear::ring?OfflineGear::secondRing:OfflineGear::ring;
            if(pins[other]==number)pins[other]=0;
        }
        pins[slot]=number;
        resolve();
        return true;
    }
};
