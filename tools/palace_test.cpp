#define PALACE_TEST
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Sapphire {
struct InstanceContent;
namespace Common {
bool offline = true;
bool isOfflineSession(){return offline;}
enum class PlayerCondition { BetweenAreas };
struct Vector3 { float x = 0, y = 0, z = 0; };
enum class ChatType { SystemMessage };
enum class BNpcType { Enemy };
struct BNpcCacheEntry { uint32_t BaseId=0, NameId=0, Level=0, instanceId=0, ActiveType=0, WanderingRange=0, LinkGroup=0, LinkFamily=0, LinkParent=0; float x=0, y=0, z=0, rotation=0; };
}
enum InstanceContentState { Created, DutyInProgress, DutyFinished, DutyReset, Terminate };
namespace StatusEffect {
struct Effect {
  uint32_t status, owner, duration;
  uint16_t param{};
  void setParam(uint16_t value){param=value;}
  uint16_t getParam() const{return param;}
  uint32_t getSrcActorId() const{return owner;}
  uint32_t getSlot() const{return status;}
};
template<typename Actor>
auto make_StatusEffect(uint32_t id, const Actor& src, const Actor&, uint32_t duration, uint32_t){
  return std::make_shared<Effect>(Effect{id,src->getId(),duration});
}
}
namespace Entity {
enum class BNpcState { Alive, Combat, JustDied, Dead };
struct Effects {
  std::unordered_map<uint32_t,std::shared_ptr<StatusEffect::Effect>> effects;
  bool hasStatusEffect(uint32_t id) const{return effects.count(id)!=0;}
  auto getStatusEffectById(uint32_t id){return hasStatusEffect(id)?effects.at(id):nullptr;}
  void removeStatusEffect(uint32_t id){effects.erase(id);}
  void addStatusEffect(const std::shared_ptr<StatusEffect::Effect>& effect){effects[effect->status]=effect;}
};
struct Player : Effects {
  uint32_t hp=100;
  uint32_t getHp() const{return hp;} uint32_t getMaxHp() const{return 100;}
  void takeDamage(uint32_t n){hp-=std::min(n,hp);alive=hp!=0;}
  void heal(uint32_t n){hp=std::min(100u,hp+n);}
  uint32_t id=0; bool alive=true, connected=true, loading=false, transferring=false;
  bool isConnected() const{return connected;} bool isLoadingComplete() const{return !loading;}
  bool hasCondition(Common::PlayerCondition) const{return transferring;}
  Common::Vector3 pos{};
  std::vector<std::string> messages;
  uint32_t getId() const{return id;}
  uint64_t getCharacterId() const{return 0x100000000ull + id;}
  bool isAlive() const{return alive;} Common::Vector3 getPos() const{return pos;}
};
struct BNpc : Effects {
  bool stunned=false, engaged=false;
  bool hasStatusEffect(uint32_t status) const{return (status==2 && stunned)||Effects::hasStatusEffect(status);}
  void aggro(const std::shared_ptr<Player>&){engaged=true;}
  uint32_t getHp() const{return hp;} Common::Vector3 getPos() const{return pos;}
  void takeDamage(uint32_t n){hp-=std::min(n,hp);alive=hp!=0;}
  uint32_t id; std::shared_ptr<Common::BNpcCacheEntry> info; uint32_t hp; Common::Vector3 pos; bool alive=true; BNpcState state=BNpcState::Alive;
  BNpc(uint32_t i,std::shared_ptr<Common::BNpcCacheEntry> inf,InstanceContent&,uint32_t h,Common::BNpcType):id(i),info(inf),hp(h){}
  void init(){} void setEncounterHp(uint32_t h){hp=h;} void resetFlags(int){} void setPos(Common::Vector3 p,bool){pos=p;}
  uint32_t getId() const{return id;} bool isAlive() const{return alive;} BNpcState getState() const{return state;}
  void hateListClear(){} void cancelSubActors(){}
};
}
struct EObj {
  uint32_t baseId=0, binding=0, instanceId=0, animation=0;
  Common::Vector3 pos{};
  bool hidden=false;
  bool getPermissionInvisibility() const { return hidden; }
  void setPos(Common::Vector3 p,bool){pos=p;}
  void setHidden(bool h){hidden=h;}
  void setAnimation(uint32_t a){animation=a;}
  void addCollisionBox(Common::Vector3,float,float,float,float){}
};
struct InstanceContent {
  uint32_t nextId=1000; InstanceContentState state=InstanceContentState::Created;
  std::unordered_map<uint32_t,uint64_t> vars;
  uint64_t getCustomVar(uint32_t key){return vars[key];}
  void setCustomVar(uint32_t key,uint64_t value){vars[key]=value;}
  bool bound=true;
  bool isPlayerBound(uint32_t) const{return bound;}
  std::unordered_map<uint32_t,std::shared_ptr<Entity::Player>> players;
  std::unordered_map<std::string,std::shared_ptr<EObj>> eobjs;
  std::vector<std::shared_ptr<Entity::BNpc>> actors;
  InstanceContentState getState() const{return state;} void setState(InstanceContentState s){state=s;}
  auto& getPlayers(){return players;} uint32_t getNextActorId(){return nextId++;}
  EObj* getEObjByName(const std::string& n){auto it=eobjs.find(n);return it==eobjs.end()?nullptr:it->second.get();}
  EObj* addEObj(const std::string& n,uint32_t baseId,uint32_t binding,uint32_t instanceId,uint32_t,Common::Vector3 pos,float,float,int hidden){
    auto obj=std::make_shared<EObj>();
    obj->baseId=baseId; obj->binding=binding; obj->instanceId=instanceId; obj->pos=pos;
    obj->hidden=hidden; eobjs[n]=obj; return obj.get();
  }
  void pushActor(std::shared_ptr<Entity::BNpc> p){actors.push_back(p);}
  std::shared_ptr<Entity::BNpc> getActiveBNpcByEntityId(uint32_t id){for(auto& a:actors)if(a->getId()==id)return a;return nullptr;}
  void removeActor(std::shared_ptr<Entity::BNpc> p){for(auto it=actors.begin();it!=actors.end();++it)if(*it==p){actors.erase(it);return;}}
};
namespace Network{namespace Util{namespace Packet{inline void sendChat(Entity::Player& p,Common::ChatType,const std::string& msg){p.messages.push_back(msg);} }}}
namespace ScriptAPI {
struct InstanceContentScript {
  explicit InstanceContentScript(uint32_t){} virtual ~InstanceContentScript()=default;
  virtual void onInit(InstanceContent&){} virtual void onUpdate(InstanceContent&,uint64_t){}
  virtual void onStateChange(InstanceContent&,InstanceContentState,InstanceContentState){}
  virtual void onEnterTerritory(InstanceContent&,Entity::Player&,uint32_t,uint16_t,uint16_t){}
  virtual void onLeaveTerritory(InstanceContent&,Entity::Player&){}
};
}
}
#define EXPOSE_SCRIPT(x)
#include "../server/Sapphire/src/xiv_offline/PalaceNative.h"
namespace Sapphire::World::Palace {
void advanceToEntrance(Entity::Player& player){
  player.pos={Rooms[0].x,Rooms[0].y,Rooms[0].z};
  player.transferring=true;
}
}
#include "../server/Sapphire/src/scripts/instances/deepdungeon/ThePalaceoftheDeadFloors110.cpp"

using namespace Sapphire;
namespace P = Sapphire::World::Palace;

void assertRouteEObjs( const InstanceContent& floor, uint32_t route )
{
  // Independent expected wall sets, including the two single-ended exits.
  static const std::vector<uint32_t> walls[] = {
    { 6279535, 6279536, 6279537, 6279553, 6279556, 6279551, 6279552 },
    { 6279535, 6279536, 6279537, 6279553, 6279556, 6279551, 6279559, 6279558 },
    { 6279564, 6279561, 6279551, 6279556, 6279553, 6279537, 6279538 },
    { 6279564, 6279561, 6279551, 6279556, 6279553, 6279537, 6279531, 6279533 }
  };
  constexpr uint32_t locks[] = { 6264256, 6264258, 6264266, 6264249, 6264260, 6264268, 6264264, 6264277 };
  std::vector<uint32_t> ids;
  auto check = [&]( uint32_t base, uint32_t binding, uint8_t room ) {
    auto it = std::find_if( floor.eobjs.begin(), floor.eobjs.end(), [&]( const auto& item ) {
      return item.second->binding == binding;
    } );
    assert( it != floor.eobjs.end() );
    const auto& obj = *it->second;
    assert( obj.baseId == base && obj.animation == 4 && obj.instanceId && !obj.hidden );
    assert( obj.pos.x == P::Rooms[ room ].x && obj.pos.z == P::Rooms[ room ].z );
    ids.push_back( obj.instanceId );
  };
  for( auto room : P::Routes[ route ] )
    check( 2000182, locks[ room ], room );
  for( size_t i = 0; i < walls[ route ].size(); ++i )
    check( 2002872, walls[ route ][ i ], P::Routes[ route ][ ( i + 1 ) / 2 ] );
  std::sort( ids.begin(), ids.end() );
  assert( std::adjacent_find( ids.begin(), ids.end() ) == ids.end() );
  assert( floor.eobjs.size() == ids.size() + 1 + P::CofferCount );
  for( uint32_t i = 0; i < P::CofferCount; ++i )
  {
    auto& obj = *floor.eobjs.at( P::cofferName( i ) );
    const auto pos = P::cofferPosition( route, i );
    assert( obj.instanceId == P::FirstCofferLayout + i && obj.pos.x == pos.x && obj.pos.y == pos.y && obj.pos.z == pos.z );
    assert( obj.baseId == ( i >= 6 ? 2006625 : i % 2 ? 2006624 : 2003800 ) && !obj.binding && obj.animation == 2 && !obj.hidden );
  }
}

void assertNativeMap()
{
  // Room centers use large-room offsets while anchors stay within the 16m box.
  for( uint32_t room = 0; room < 8; ++room )
  {
    float x, z;
    P::roomCenter( room, x, z );
    const float ex = room == 4 ? -355.f : room == 5 ? -300.f : room == 7 ? -235.f : P::Rooms[ room ].x;
    const float ez = room == 4 ? 358.f : room == 5 ? 300.f : room == 7 ? 256.f : P::Rooms[ room ].z;
    assert( x == ex && z == ez );
    assert( std::fabs( x - P::Rooms[ room ].x ) <= 16.f );
    assert( std::fabs( z - P::Rooms[ room ].z ) <= 16.f );
  }

  assert( P::discover( P::RouteCount, 0xFFFFFFFFu, 0.f, 0.f ) == 0 );
  // The southern passage is visible on the walkway before the room center
  // comes within 16 m. A clear must never precede its map tile.
  constexpr auto beforePassage = 1u | ( 1u << 2 ) | ( 1u << 5 ) | ( 1u << 1 );
  constexpr auto withPassage = beforePassage | ( 1u << 4 );
  assert( P::discover( 3, beforePassage, -355.75f, 329.f ) == beforePassage );
  uint32_t occupied = 1;
  assert( P::discover( 3, beforePassage, -355.75f, 335.66f, 1, &occupied ) == withPassage );
  assert( occupied == 1 );
  assert( P::discover( 3, withPassage, -355.f, 344.3f, 1, &occupied ) == withPassage && occupied == 4 );
  assert( P::discover( 3, beforePassage, -355.75f, 340.64f ) == withPassage );

  for( uint32_t route = 0; route < P::RouteCount; ++route )
  {
    uint32_t routeMask = 0;
    for( uint32_t i = 0; i < P::GuardCount + 2; ++i )
      routeMask |= 1u << P::Routes[ route ][ i ];

    // The short boss map must drop stale normal rooms, even after Sight.
    const auto arena = 1u | ( 1u << P::Routes[route][1] ) | ( 1u << 5 );
    assert( P::discover( route, routeMask, 0.f, 0.f, 10 ) == arena );
    assert( P::discover( route, routeMask, 0.f, 0.f, 20 ) == routeMask );
    assert( P::objective( route, 0, 0.f, 0.f, 10 ).find( "Deathgaze" ) != std::string::npos );
    assert( P::objective( route, 1, 0.f, 0.f, 10 ).find( "passage is open" ) != std::string::npos );
    assert( P::objective( route, 1, 0.f, 0.f, 20 ).find( "guard 2" ) != std::string::npos );

    // At every exit the tile is revealed before stepping into the clear radius.
    const auto& exit = P::target( route, P::GuardCount );
    const auto exitMask = 1u | ( 1u << P::Routes[ route ][ P::GuardCount + 1 ] );
    for( float offset : { -10.f, -P::GoalRadius, P::GoalRadius, 10.f } )
    {
      assert( P::discover( route, 0, exit.x + offset, exit.z ) == exitMask );
      assert( P::discover( route, 0, exit.x, exit.z + offset ) == exitMask );
    }

    // Entry is always known and seen bits from other routes do not leak.
    assert( P::discover( route, 0, 1000.f, 1000.f ) == 1u );
    assert( P::discover( route, 0xFFFFFFFFu, 1000.f, 1000.f ) == routeMask );
    for( uint32_t room = 1; room < 8; ++room )
    {
      if( routeMask & ( 1u << room ) )
        continue;
      assert( P::discover( route, 1u << room, 1000.f, 1000.f ) == 1u );
      float x, z;
      P::roomCenter( room, x, z );
      assert( P::discover( route, 0, x, z ) == 1u );
      assert( P::discover( route, 0, P::Rooms[ room ].x, P::Rooms[ room ].z ) == 1u );
    }

    // Walking through route centers and anchors discovers only that room.
    for( uint32_t i = 0; i < P::GuardCount + 2; ++i )
    {
      const uint32_t room = P::Routes[ route ][ i ];
      const uint32_t expected = 1u | ( 1u << room );
      float x, z;
      P::roomCenter( room, x, z );
      assert( P::discover( route, 0, x, z ) == expected );
      assert( P::discover( route, 0, P::Rooms[ room ].x, P::Rooms[ room ].z ) == expected );
      assert( P::discover( route, 0, x + 16.f, z + 16.f ) == expected );
    }

    // Discovery box is inclusive at 16m and excludes just beyond it.
    float cx, cz;
    P::roomCenter( 5, cx, cz );
    const uint32_t room5 = 1u | ( 1u << 5 );
    assert( P::discover( route, 0, cx + 16.f, cz ) == room5 );
    assert( P::discover( route, 0, cx, cz - 16.f ) == room5 );
    assert( P::discover( route, 0, cx + 16.01f, cz ) == 1u );
    assert( P::discover( route, 0, cx, cz - 16.01f ) == 1u );

    // Each floor is encoded against the physical room grid, including
    // both sides of each corridor and the short Floor 10 boss path.
    for( uint32_t n = 1; n <= P::LastFloor; ++n )
    {
      const auto count = P::objectiveCount( n ) + 2;
      const auto cells = P::nativeRooms( route, 1, n );
      const auto revealed = P::nativeRooms( route, 0xff, n );
      uint32_t current = 0;
      assert( std::count_if( cells.begin(), cells.end(), []( auto c ){ return c != 0; } ) == count );
      for( uint32_t i = 0; i < count; ++i )
      {
        const auto room = P::Routes[ route ][ i ];
        const auto cell = P::MapCell[ room ];
        const auto& p = P::Rooms[ room ];
        assert( ( P::discover( route, 0xff, p.x, p.z, n, &current ) & ( 1u << room ) ) && current == room );
        P::discover( route, 0xff, 0, 0, n, &current );
        assert( current == room );
        assert( ( cells[ cell ] & 0xf0 ) == ( i == 0 ? 0xc0 : i + 1 == count ? 0x20 : 0 ) );
        assert( revealed[ cell ] == ( cells[ cell ] | 0x80 ) );
        if( !i ) continue;
        const auto prev = P::MapCell[ P::Routes[ route ][ i - 1 ] ];
        switch( cell - prev )
        {
          case 1: assert( prev / 5 == cell / 5 && ( cells[ prev ] & 8 ) && ( cells[ cell ] & 4 ) ); break;
          case -1: assert( prev / 5 == cell / 5 && ( cells[ prev ] & 4 ) && ( cells[ cell ] & 8 ) ); break;
          case 5: assert( ( cells[ prev ] & 2 ) && ( cells[ cell ] & 1 ) ); break;
          case -5: assert( ( cells[ prev ] & 1 ) && ( cells[ cell ] & 2 ) ); break;
          default: assert( false );
        }
      }
    }
  }
  const std::array< uint8_t, 25 > empty{};
  assert( P::passageProgress( 1, 0 ) == 0 && P::passageProgress( 1, 1 ) == 3 );
  assert( P::passageProgress( 1, 2 ) == 7 && P::passageProgress( 1, 3 ) == 11 );
  assert( P::passageProgress( 10, 0 ) == 0 && P::passageProgress( 10, 1 ) == 11 );
  assert( P::nativeRooms( P::RouteCount, 1, 1 ) == empty );
  assert( P::nativeRooms( 0, 1, 0 ) == empty && P::nativeRooms( 0, 1, 201 ) == empty );
  for( uint32_t floor = 1; floor <= 50; ++floor )
  {
    assert( P::setContentId( floor ) == 60001u + ( floor - 1 ) / P::FloorsPerSet );
    assert( P::nativeFloor( floor ) == 1 + ( floor - 1 ) % 10 );
  }
  for( uint32_t floor = 51; floor <= P::LastFloor; ++floor )
  {
    assert( P::setContentId( floor ) == 60001 );
    assert( P::nativeFloor( floor ) == floor );
  }
  assert( P::nativeFloor( 0 ) == 0 && P::nativeFloor( 201 ) == 0 );
  assert( P::setContentId( 0 ) == 0 && P::setContentId( 201 ) == 0 && P::setContentId( 0xFFFFFFFFu ) == 0 );
  InstanceContent f;
  f.setCustomVar( P::Sight, 1 );
  f.setCustomVar( P::Strength, 2 );
  f.setCustomVar( P::Steel, 3 );
  f.setCustomVar( P::Purity, 4 );
  assert( P::packedPomanders( f ) == 0xc0e4 );
  assert( std::string( P::pomanderCommand( 1 ) ) == "sight" && std::string( P::pomanderCommand( 2 ) ) == "strength" );
  assert( std::string( P::pomanderCommand( 3 ) ) == "steel" && std::string( P::pomanderCommand( 7 ) ) == "purity" );
  assert( !P::pomanderCommand( 0 ) && !P::pomanderCommand( 16 ) && !P::pomanderCommand( 0xffffffff ) );
}

void assertRewards()
{
  InstanceContent floor;
  std::mt19937 rng( 109 );
  uint32_t outcomes[ P::NormalCount ]{}, mimics = 0;
  for( int trial = 0; trial < 128; ++trial )
  {
    P::rollRewards( floor, rng );
    const auto index = floor.getCustomVar( P::MimicIndex );
    assert( index == 6 || index == 7 );
    mimics |= 1u << ( index - 6 );
    for( uint32_t i = 0; i < P::NormalCount; ++i )
    {
      const auto key = floor.getCustomVar( P::RewardBase + i );
      assert( i % 2 ? ( key == P::Arm || key == P::Armor )
                    : ( key == P::Sight || key == P::Strength || key == P::Steel ) );
      outcomes[ i ] |= 1u << ( key - P::Arm );
      assert( !P::collect( floor, i ).empty() && P::collect( floor, i ).empty() );
    }
    assert( floor.getCustomVar( P::Arm ) + floor.getCustomVar( P::Armor ) == 3 );
    P::resetItems( floor );
  }
  assert( mimics == 3 );
  for( uint32_t i = 0; i < P::NormalCount; ++i )
    assert( outcomes[ i ] == ( i % 2 ? 3u : 28u ) );
  floor.setCustomVar( P::Arm, P::MaxRank );
  floor.setCustomVar( P::Armor, P::MaxRank - 1 );
  floor.setCustomVar( P::RewardBase + 1, P::Arm );
  floor.setCustomVar( P::RewardBase + 3, P::Armor );
  assert( !P::collect( floor, 1 ).empty() && floor.getCustomVar( P::Armor ) == P::MaxRank );
  assert( !P::collect( floor, 3 ).empty() && P::collect( floor, 3 ).empty() );
  assert( floor.getCustomVar( P::Arm ) == P::MaxRank && floor.getCustomVar( P::Armor ) == P::MaxRank );
  assert( P::outgoing( floor, 100, 1 ) == 130 && P::incoming( floor, 100, 1 ) == 70 );
  for( uint32_t i = 0; i < P::NormalCount; i += 2 )
  {
    floor.setCustomVar( P::RewardBase + i, P::Steel );
    assert( !P::collect( floor, i ).empty() );
  }
  assert( floor.getCustomVar( P::Steel ) == 3 );
}

void assertItems()
{
  constexpr uint64_t now = 5000000000ull;
  for( uint32_t route = 0; route < P::RouteCount; ++route )
  {
    InstanceContent floor;
    floor.setCustomVar( P::Route, route );
    const auto start = P::nearbyCoffers( floor, P::Rooms[ 0 ] );
    assert( start.count == 2 && start.nearest == 0 );
    auto edge = P::cofferPosition( route, 0 );
    edge.x -= 7.f;
    assert( P::nearbyCoffers( floor, edge ).count == 1 );
    edge.x -= .01f;
    assert( !P::nearbyCoffers( floor, edge ).count );
    P::usePomander( floor, "strength", now );
    assert( !floor.getCustomVar( P::StrengthUntil ) && P::outgoing( floor, 100, now ) == 100 );
    assert( P::collect( floor, P::CofferCount ).empty() );
    constexpr uint32_t fixture[] = { P::Sight, P::Arm, P::Strength, P::Armor, P::Steel, P::Arm };
    for( uint32_t i = 0; i < P::NormalCount; ++i )
    {
      floor.setCustomVar( P::RewardBase + i, fixture[ i ] );
      auto pos = P::cofferPosition( route, i );
      assert( P::nearbyCoffers( floor, pos ).nearest == i );
      assert( !P::collect( floor, i ).empty() && P::collect( floor, i ).empty() );
    }
    assert( !P::nearbyCoffers( floor, P::Rooms[ 0 ] ).count );
    assert( P::outgoing( floor, 100, now ) == 120 && P::incoming( floor, 100, now ) == 90 );
    P::usePomander( floor, "sight", now );
    uint32_t mask = 0;
    for( auto room : P::Routes[ route ] ) mask |= 1u << room;
    assert( floor.getCustomVar( P::SeenRooms ) == mask && !floor.getCustomVar( P::Sight ) );
    P::usePomander( floor, "strength", now );
    P::usePomander( floor, "steel", now );
    P::usePomander( floor, "strength", now + 1000 );
    assert( floor.getCustomVar( P::StrengthUntil ) == now + 480000 && !floor.getCustomVar( P::Strength ) );
    assert( P::outgoing( floor, 100, now ) == 156 && P::incoming( floor, 100, now ) == 54 );
    assert( !P::outgoing( floor, 0, now ) && P::incoming( floor, 1, now ) == 1 );
    assert( P::healing( floor, 100, now + 479999 ) == 130 );
    assert( P::secondsLeft( now + 480000, now + 479999 ) == 1 );
    assert( P::healing( floor, 100, now + 480000 ) == 100 );
    assert( P::incoming( floor, 100, now + 480000 ) == 90 );
  }
}

void assertLegalTrapSites( InstanceContent& floor )
{
  const auto first = floor.getCustomVar( P::TrapKind0 ), second = floor.getCustomVar( P::TrapKind1 );
  assert( first != second && std::max( first, second ) < static_cast< uint32_t >( P::TrapKind::Count ) );
  const uint32_t mine = floor.getCustomVar( P::TrapSite0 );
  const uint32_t weak = floor.getCustomVar( P::TrapSite1 );
  assert( mine < P::TrapSiteCount && weak < P::TrapSiteCount );
  assert( mine / P::SitesPerRoom != weak / P::SitesPerRoom );
}

void assertTraps()
{
  constexpr float offsets[] = { -3.f, 0.f, 3.f };
  for( uint32_t route = 0; route < P::RouteCount; ++route )
  {
    for( uint32_t site = 0; site < P::TrapSiteCount; ++site )
    {
      const auto& landing = P::Landings[ P::Routes[ route ][ site / P::SitesPerRoom + 1 ] ];
      const auto pos = P::trapPosition( route, site );
      assert( pos.x == landing.x + offsets[ site % P::SitesPerRoom ] );
      assert( pos.y == landing.y && pos.z == landing.z + 3.f );
      for( const auto& pad : P::Landings )
        assert( std::hypot( pos.x - pad.x, pos.z - pad.z ) > 1.5f );
      for( const auto& anchor : P::Rooms )
        assert( std::hypot( pos.x - anchor.x, pos.z - anchor.z ) > 1.5f );
      for( uint32_t chest = 0; chest < P::CofferCount; ++chest )
      {
        const auto c = P::cofferPosition( route, chest );
        assert( std::hypot( pos.x - c.x, pos.z - c.z ) > 1.5f );
      }
    }
  }

  // Old route-0 site 0 was fixed at (-367.17, 297.51); new sites span rooms and offsets.
  assert( std::fabs( P::trapPosition( 0, 0 ).x - ( -370.17f ) ) < 0.001f );
  assert( std::fabs( P::trapPosition( 0, 0 ).z - 297.51f ) < 0.001f );
  assert( std::fabs( P::trapPosition( 2, 0 ).x - ( -303.05f ) ) < 0.001f );
  assert( std::fabs( P::trapPosition( 2, 0 ).z - 242.17f ) < 0.001f );

  // Two distinct guard rooms, independent sites, repeats allowed; cover all 54 rolls.
  InstanceContent floor;
  std::mt19937 rng( 424242 );
  uint64_t combos = 0;
  uint32_t kinds = 0;
  constexpr uint32_t ComboCount = P::GuardCount * ( P::GuardCount - 1 ) * P::SitesPerRoom * P::SitesPerRoom;
  assert( ComboCount == 54 );
  for( int roll = 0; roll < 4096; ++roll )
  {
    P::rollTraps( floor, rng );
    assertLegalTrapSites( floor );
    kinds |= 1u << ( floor.getCustomVar( P::TrapKind0 ) * 4 + floor.getCustomVar( P::TrapKind1 ) );
    const uint32_t mine = floor.getCustomVar( P::TrapSite0 );
    const uint32_t weak = floor.getCustomVar( P::TrapSite1 );
    assert( mine < P::TrapSiteCount && weak < P::TrapSiteCount );
    const uint32_t mineRoom = mine / P::SitesPerRoom, weakRoom = weak / P::SitesPerRoom;
    assert( mineRoom != weakRoom );
    const uint32_t pair = mineRoom * ( P::GuardCount - 1 ) +
                          ( weakRoom > mineRoom ? weakRoom - 1 : weakRoom );
    const uint32_t bit = pair * P::SitesPerRoom * P::SitesPerRoom +
                         ( mine % P::SitesPerRoom ) * P::SitesPerRoom +
                         ( weak % P::SitesPerRoom );
    assert( bit < ComboCount );
    combos |= 1ull << bit;
  }
  assert( combos == ( 1ull << ComboCount ) - 1 );
  assert( kinds == 0x7bde ); // Every ordered pair except the diagonal.

  floor.setCustomVar( P::TrapSite0, 1 );
  floor.setCustomVar( P::TrapSite1, 4 );
  floor.setCustomVar( P::Triggered, 0 );
  floor.setCustomVar( P::SightActive, 0 );
  assert( P::visibleTraps( floor ) == 0 );
  floor.setCustomVar( P::SightActive, 1 );
  assert( P::visibleTraps( floor ) == ( ( 1u << 1 ) | ( 1u << 4 ) ) );
  floor.setCustomVar( P::Triggered, 1 );
  assert( P::visibleTraps( floor ) == ( 1u << 4 ) );
  floor.setCustomVar( P::Triggered, 2 );
  assert( P::visibleTraps( floor ) == ( 1u << 1 ) );
  floor.setCustomVar( P::Triggered, 3 );
  assert( P::visibleTraps( floor ) == 0 );
  floor.setCustomVar( P::TrapSite0, 8 );
  floor.setCustomVar( P::TrapSite1, 2 );
  floor.setCustomVar( P::Triggered, 0 );
  assert( P::visibleTraps( floor ) == ( ( 1u << 8 ) | ( 1u << 2 ) ) );
  P::resetItems( floor );
  assert( !floor.getCustomVar( P::TrapSite0 ) && !floor.getCustomVar( P::TrapSite1 ) &&
          !floor.getCustomVar( P::Triggered ) && !floor.getCustomVar( P::SightActive ) );
}

void pinTraps( InstanceContent& floor, P::TrapKind first, P::TrapKind second )
{
  floor.setCustomVar( P::TrapKind0, static_cast< uint32_t >( first ) );
  floor.setCustomVar( P::TrapKind1, static_cast< uint32_t >( second ) );
}

void assertHazards()
{
  for( uint32_t route = 0; route < P::RouteCount; ++route )
  {
    ThePalaceoftheDeadFloors110 script;
    InstanceContent floor;
    auto player = std::make_shared<Entity::Player>();
    player->id = 4;
    floor.players[4] = player;
    script.onInit( floor );
    floor.setCustomVar( P::Route, route );
    floor.setState( DutyInProgress );
    script.onStateChange( floor, Created, DutyInProgress );
    assertLegalTrapSites( floor );
    auto actor = [&]( uint32_t key ) { return floor.getActiveBNpcByEntityId( floor.getCustomVar( key ) ); };
    auto move = [&]( P::Room pos ) { player->pos = { pos.x, pos.y, pos.z }; };
    auto tick = [&]( uint64_t time ) { script.onUpdate( floor, time ); };
    // Both old fixed spots must be safe when the rolled sites move elsewhere.
    pinTraps( floor, P::TrapKind::Mine, P::TrapKind::Weakness );
    floor.setCustomVar( P::TrapSite0, 8 );
    floor.setCustomVar( P::TrapSite1, 2 );
    const auto mineName = "PalaceTrap_" + std::to_string( P::trapLayout( route, 8 ) );
    const auto weakName = "PalaceTrap_" + std::to_string( P::trapLayout( route, 2 ) );
    assert( !floor.getEObjByName( mineName ) && !floor.getEObjByName( weakName ) );
    floor.setCustomVar( P::SightActive, 1 );
    move( P::trapPosition( route, 1 ) );
    tick( 1 );
    auto mine = floor.getEObjByName( mineName );
    auto weakness = floor.getEObjByName( weakName );
    assert( mine && weakness && mine->baseId == 2001966 && weakness->baseId == 2001966 );
    assert( !mine->hidden && !weakness->hidden && mine->pos.x == P::trapPosition( route, 8 ).x );
    assert( player->messages.back() == "Sight reveals an armed trap 3m east." );
    const auto warnings = player->messages.size();
    tick( 1 );
    assert( player->messages.size() == warnings );
    move( P::trapPosition( route, 4 ) );
    tick( 2 );
    assert( !floor.getCustomVar( P::Triggered ) );
    move( P::trapPosition( route, 8 ) );
    tick( 3 );
    assert( player->hp == 20 && P::visibleTraps( floor ) == ( 1u << 2 ) );
    assert( mine->hidden && !weakness->hidden );
    move( P::trapPosition( route, 2 ) );
    tick( 4 );
    assert( floor.getCustomVar( P::WeakUntil ) == 60004 && !P::visibleTraps( floor ) );
    assert( mine->hidden && weakness->hidden );
    floor.setState( DutyReset );
    script.onStateChange( floor, DutyInProgress, DutyReset );
    floor.setState( DutyInProgress );
    script.onStateChange( floor, DutyReset, DutyInProgress );
    assertLegalTrapSites( floor );
    player->hp = 100;
    pinTraps( floor, P::TrapKind::Mine, P::TrapKind::Weakness );
    floor.setCustomVar( P::TrapSite0, 1 );
    floor.setCustomVar( P::TrapSite1, 4 );
    auto guard = actor( P::Guard );
    const auto landing = P::Landings[ P::Routes[ route ][ 1 ] ];
    move( landing );
    tick( 10 );
    assert( !floor.getCustomVar( P::Triggered ) && P::nearbyCoffers( floor, player->pos ).count == 3 );
    floor.setCustomVar( P::MimicIndex, 6 );
    P::openCoffer( floor, player->pos, 6 );
    assert( floor.getCustomVar( P::BronzePending ) == 6 && P::collect( floor, 6 ).empty() );
    tick( 100 );
    auto mimic = actor( P::Mimic );
    assert( mimic && mimic->engaged && mimic->info->instanceId == P::MimicLayout && mimic != guard );
    assert( !floor.getCustomVar( P::BronzePending ) && !floor.getCustomVar( P::Kills ) );
    move( P::trapPosition( route, 1 ) );
    player->pos.y += 3;
    tick( 200 );
    assert( !floor.getCustomVar( P::Triggered ) );
    player->pos.y -= 3;
    tick( 300 );
    tick( 400 );
    assert( floor.getCustomVar( P::Triggered ) == 1 && player->hp == 20 && guard->hp == 20 && mimic->hp == 22 );
    tick( 3100 );
    assert( floor.getCustomVar( P::CastEnd ) == 8100 );
    mimic->stunned = route % 2 != 0;
    tick( 3200 );
    tick( 8100 );
    assert( !floor.getCustomVar( P::CastEnd ) );
    mimic->takeDamage( mimic->hp );
    tick( 8200 );
    assert( !actor( P::Mimic ) && actor( P::Guard ) == guard && !floor.getCustomVar( P::Kills ) );
    floor.removeActor( mimic );
    move( P::trapPosition( route, 4 ) );
    tick( 9000 );
    tick( 11100 );
    assert( floor.getCustomVar( P::Triggered ) == 3 && floor.getCustomVar( P::WeakUntil ) == 69000 );
    const bool pox = route % 2 == 0;
    assert( player->hp == ( pox ? 19 : 20 ) );
    assert( P::outgoing( floor, 100, 11100 ) == ( pox ? 72 : 80 ) );
    assert( P::incoming( floor, 100, 11100 ) == 120 );
    floor.setCustomVar( P::StrengthUntil, 60000 );
    floor.setCustomVar( P::SteelUntil, 60000 );
    assert( P::outgoing( floor, 100, 11100 ) == ( pox ? 94 : 104 ) );
    assert( P::incoming( floor, 100, 11100 ) == 72 );
    const auto carried = route % 4;
    floor.setCustomVar( P::Purity, carried );
    P::openCoffer( floor, player->pos, 7 );
    tick( 11500 );
    const auto stacked = std::min( carried + 1, P::MaxPomanders );
    assert( player->hp == ( pox ? 69 : 70 ) && floor.getCustomVar( P::Purity ) == stacked );
    P::usePomander( floor, "purity", 12000 );
    assert( !floor.getCustomVar( P::PoxUntil ) && floor.getCustomVar( P::Purity ) == stacked - ( pox ? 1 : 0 ) );
    assert( P::outgoing( floor, 100, 69000 ) == 100 && P::incoming( floor, 100, 69000 ) == 100 );
    floor.setState( DutyReset );
    script.onStateChange( floor, DutyInProgress, DutyReset );
    for( uint32_t key = P::MimicIndex; key <= P::Lure2; ++key ) assert( !floor.getCustomVar( key ) );
    assert( floor.actors.empty() && !floor.getEObjByName( P::cofferName( 6 ) )->hidden );
    floor.setState( DutyInProgress );
    script.onStateChange( floor, DutyReset, DutyInProgress );
    assertLegalTrapSites( floor );
    pinTraps( floor, P::TrapKind::Mine, P::TrapKind::Weakness );
    floor.setCustomVar( P::TrapSite0, 1 );
    floor.setCustomVar( P::TrapSite1, 4 );
    floor.setCustomVar( P::MimicIndex, 7 );
    P::openCoffer( floor, player->pos, 7 );
    tick( 80000 );
    assert( actor( P::Mimic ) && floor.getCustomVar( P::Triggered ) == 2 );
    tick( 83000 );
    auto other = actor( P::Mimic );
    other->takeDamage( 24 );
    tick( 84000 );
    assert( floor.getCustomVar( P::CastEnd ) == 88000 );
    other->takeDamage( 1 );
    tick( 84500 );
    assert( !floor.getCustomVar( P::CastEnd ) &&
            floor.getCustomVar( P::Alert ) == static_cast< uint32_t >( P::HazardEvent::Interrupted ) );
    player->hp = 1;
    move( P::trapPosition( route, 1 ) );
    tick( 90000 );
    assert( floor.getCustomVar( P::Triggered ) == 3 && player->hp == 1 && player->isAlive() );
    assert( !floor.getCustomVar( P::PoxUntil ) && other->hp == 85 );
    script.onLeaveTerritory( floor, *player );
    assert( floor.actors.empty() && !floor.getCustomVar( P::Triggered ) );
  }
  // A wipe hides an armed marker. Re-entering the same physical room from
  // a different route reuses it, without moving the shared group.
  for( uint32_t route = 0; route < P::RouteCount; ++route )
  {
    ThePalaceoftheDeadFloors110 script;
    InstanceContent floor;
    auto player = std::make_shared<Entity::Player>();
    player->id = 4;
    floor.players[4] = player;
    script.onInit( floor );
    auto reveal = [&]( uint32_t path, uint32_t site ) {
      floor.setCustomVar( P::Route, path );
      floor.setState( DutyInProgress );
      script.onStateChange( floor, Created, DutyInProgress );
      pinTraps( floor, P::TrapKind::Mine, P::TrapKind::Weakness );
      floor.setCustomVar( P::TrapSite0, site );
      floor.setCustomVar( P::TrapSite1, 4 );
      floor.setCustomVar( P::SightActive, 1 );
      const auto start = P::Rooms[ 0 ];
      player->pos = { start.x, start.y, start.z };
      script.onUpdate( floor, 1 );
      return floor.getEObjByName( "PalaceTrap_" + std::to_string( P::trapLayout( path, site ) ) );
    };
    auto mine = reveal( route, 8 );
    auto weak = floor.getEObjByName( "PalaceTrap_" + std::to_string( P::trapLayout( route, 4 ) ) );
    assert( mine && !mine->hidden && weak && !weak->hidden );
    const auto count = floor.eobjs.size();
    floor.setState( DutyReset );
    script.onStateChange( floor, DutyInProgress, DutyReset );
    assert( mine->hidden && weak->hidden );
    auto reused = reveal( route ^ 2, 2 );
    assert( reused == mine && !mine->hidden && !weak->hidden && floor.eobjs.size() == count );
  }
  assert( !P::trapLayout( P::RouteCount, 0 ) && !P::trapLayout( 0, P::TrapSiteCount ) );
}

void assertNewTraps()
{
  ThePalaceoftheDeadFloors110 script;
  InstanceContent f;
  auto player = std::make_shared<Entity::Player>();
  player->id = 6;
  f.players[6] = player;
  script.onInit( f );
  f.setState( DutyInProgress );
  script.onStateChange( f, Created, DutyInProgress );
  auto move = [&]( uint32_t site, uint64_t now ) {
    auto p = P::trapPosition( f.getCustomVar( P::Route ), site );
    player->pos = { p.x, p.y, p.z };
    script.onUpdate( f, now );
  };
  pinTraps( f, P::TrapKind::Impeding, P::TrapKind::Luring );
  f.setCustomVar( P::TrapSite0, 0 );
  f.setCustomVar( P::TrapSite1, 7 );
  f.setCustomVar( P::SightActive, 1 );
  auto silence = StatusEffect::make_StatusEffect( 7, player, player, 45000, 1000 );
  player->addStatusEffect( silence );
  move( 0, 100 );
  auto guard = f.getActiveBNpcByEntityId( f.getCustomVar( P::Guard ) );
  assert( guard->hasStatusEffect( 6 ) && guard->hasStatusEffect( 7 ) );
  assert( player->getStatusEffectById( 7 ) == silence && player->getStatusEffectById( 6 )->duration == 10000 );
  assert( P::visibleTraps( f ) == 128 && f.getCustomVar( P::Triggered ) == 1 );
  move( 7, 200 );
  move( 7, 3199 );
  assert( f.actors.size() == 4 && !P::visibleTraps( f ) );
  for( unsigned j = 0; j < P::LureCount; ++j )
  {
    auto mob = f.getActiveBNpcByEntityId( f.getCustomVar( P::Lure0 + j ) );
    assert( mob && !mob->engaged && mob->hp == 25 && P::isPalaceEnemy( f, mob->id ) );
    if( !j ) { mob->takeDamage( 25 ); f.removeActor( mob ); }
  }
  move( 7, 3200 );
  assert( !f.getCustomVar( P::Lure0 ) && !f.getCustomVar( P::LureAt ) && !f.getCustomVar( P::Kills ) );
  for( unsigned j = 1; j < P::LureCount; ++j )
    assert( f.getActiveBNpcByEntityId( f.getCustomVar( P::Lure0 + j ) )->engaged );
  script.onLeaveTerritory( f, *player );
  assert( f.actors.empty() && player->getStatusEffectById( 7 ) == silence && !player->hasStatusEffect( 6 ) );
}

void assertBoss( ThePalaceoftheDeadFloors110& script, InstanceContent& f, Entity::Player& player, Entity::BNpc& boss )
{
  using Event = P::HazardEvent;
  const auto exit = f.getEObjByName( "PalaceFloorOne_Passage" );
  player.hp = 100;
  player.pos = exit->pos;
  auto update = [&]( uint64_t now ) {
    script.onUpdate( f, now );
    assert( exit->hidden && !f.getCustomVar( P::Kills ) );
    return static_cast< Event >( f.getCustomVar( P::Alert ) );
  };
  update( 1 );
  assert( !f.getCustomVar( P::CastStart ) && !P::nearbyCoffers( f, P::Rooms[0] ).count );
  assert( !P::nearbyCoffers( f, P::cofferPosition( f.getCustomVar( P::Route ), 0 ) ).count );
  f.setCustomVar( P::SightActive, 0 );
  f.setCustomVar( P::Sight, 1 );
  P::usePomander( f, "sight", 1 );
  assert( f.getCustomVar( P::Sight ) == 1 && !f.getCustomVar( P::SightActive ) );
  boss.state = Entity::BNpcState::Combat;
  player.pos = boss.pos;
  player.pos.x += 3;
  update( 1000 );
  assert( update( 3000 ) == Event::Whipcrack && player.hp < 100 );
  const auto hp = player.hp;
  assert( update( 6000 ) == Event::Stormwind );
  player.pos.x -= 6;
  assert( update( 9000 ) == Event::Dodged && player.hp == hp );
  assert( update( 12000 ) == Event::Bombination );
  player.pos.x = boss.pos.x + 6.f;
  update( 14999 );
  assert( player.hp == hp && !player.hasStatusEffect( 9 ) );
  assert( update( 15000 ) == Event::Slowed && player.hp < hp && player.hasStatusEffect( 9 ) );
  const auto slowHp = player.hp;
  assert( update( 18000 ) == Event::Lumisphere );
  player.pos.x -= 7;
  assert( update( 21000 ) == Event::Dodged && player.hp == slowHp );
  assert( update( 24000 ) == Event::Aeroblast );
  player.pos.x += 10;
  assert( update( 27000 ) == Event::Windburn && player.hp < slowHp && player.hasStatusEffect( 235 ) );
  const auto windHp = player.hp;
  update( 30000 );
  assert( player.hp < windHp && update( 33000 ) == Event::Stormwind );
  update( 36000 );
  update( 39000 );
  assert( update( 42000 ) == Event::Dodged );
  update( 45000 );
  assert( f.getCustomVar( P::CastEnd ) == 48000 );
  player.alive = false;
  update( 46000 );
  assert( !f.getCustomVar( P::CastEnd ) && !player.hasStatusEffect( 9 ) && !player.hasStatusEffect( 235 ) );
  player.alive = true;
  const auto restored = player.hp;
  update( 50000 );
  assert( player.hp == restored && f.getCustomVar( P::CastStart ) == 52000 );
  player.pos = exit->pos;
}

void assertSets( const std::filesystem::path& dir )
{
  ThePalaceoftheDeadFloors110 script;
  auto player = std::make_shared<Entity::Player>();
  player->id = 23;
  const auto id = player->getCharacterId();
  P::Ranks saved;
  for( uint32_t start = 1; start <= P::LastFloor; start += P::FloorsPerSet )
  {
    InstanceContent f;
    f.players[player->id] = player;
    script.onInit( f );
    f.setCustomVar( P::SetStart, start );
    auto setState = [&]( InstanceContentState state ) {
      auto prev = f.state;
      f.setState( state );
      script.onStateChange( f, prev, state );
    };
    setState( DutyInProgress );
    uint32_t previous = P::RouteCount, seen = 0;
    auto passage = f.getEObjByName( "PalaceFloorOne_Passage" );
    assert( P::loadRanks( dir, id, saved ) && saved.checkpoint == start - 1 );
    bool wipe = start == 11;
    for( uint32_t n = start; n < start + P::FloorsPerSet; ++n )
    {
      assert( f.state == DutyInProgress && f.getCustomVar( P::FloorNumber ) == n );
      const auto route = f.getCustomVar( P::Route );
      assert( route < P::RouteCount && route != previous && passage->hidden && !f.getCustomVar( P::Kills ) );
      previous = route;
      if( ( n - start ) % 4 == 0 ) seen = 0;
      assert( !( seen & ( 1u << route ) ) );
      seen |= 1u << route;
      const auto required = n == 10 ? 1u : 3u;
      const auto& goal = P::target( route, required );
      assert( passage->pos.x == goal.x && passage->pos.z == goal.z );
      for( uint32_t i = 0; i < P::CofferCount; ++i )
      {
        const auto chest = f.getEObjByName( P::cofferName( i ) );
        const auto pos = P::cofferPosition( route, i );
        assert( chest->hidden == ( n == 10 ) && chest->pos.x == pos.x && chest->pos.z == pos.z );
      }
      for( const auto& edge : P::Corridors )
      {
        const auto& path = P::Routes[ route ];
        bool active = false;
        for( uint32_t j = 0; j <= required; ++j )
          active |= ( edge.a == path[j] && edge.b == path[j+1] ) || ( edge.b == path[j] && edge.a == path[j+1] );
        for( auto wall : { edge.wallAtA, edge.wallAtB } )
        {
          if( !wall ) continue;
          auto obj = f.getEObjByName( "PalaceGroup_" + std::to_string( wall ) );
          assert( active ? obj && obj->animation == 4 : !obj || obj->animation == 2 );
        }
      }
      assert( !f.getCustomVar( P::Opened ) && !f.getCustomVar( P::SightActive ) && !f.getCustomVar( P::SeenRooms ) );
      if( n == start )
      {
        assert( !f.getCustomVar( P::Steel ) && !f.getCustomVar( P::StrengthUntil ) && f.getCustomVar( P::Arm ) == saved.arm );
        f.setCustomVar( P::Steel, 2 );
        f.setCustomVar( P::StrengthUntil, 900000 );
        f.setCustomVar( P::Arm, saved.arm + 1 );
      }
      assert( f.getCustomVar( P::Steel ) == 2 && f.getCustomVar( P::StrengthUntil ) == 900000 );
      assert( f.getCustomVar( P::Arm ) == saved.arm + 1 );
      f.setCustomVar( P::SightActive, 1 );
      assert( ( P::visibleTraps( f ) == 0 ) == ( n % 10 == 0 ) );
      if( n % 10 ) assertLegalTrapSites( f );
      f.setCustomVar( P::Opened, 1 );
      f.getEObjByName( P::cofferName( 0 ) )->setHidden( true );
      if( wipe && n == 19 )
      {
        wipe = false;
        setState( DutyReset );
        setState( DutyInProgress );
        n = start - 1;
        continue;
      }
      player->pos = passage->pos;
      for( uint32_t k = 0; k < required; ++k )
      {
        auto mob = f.getActiveBNpcByEntityId( f.getCustomVar( P::Guard ) );
        assert( mob && mob->hp == ( n == 10 ? 420 : n % 10 == 0 && k == 2 ? 300 : 100 + 25 * k ) );
        if( n == 10 )
        {
          assert( mob->info->BaseId == 58 && mob->info->NameId == 4986 );
          assertBoss( script, f, *player, *mob );
        }
        mob->takeDamage( mob->hp );
        // The script observes the dead actor before the normal corpse removal.
        script.onUpdate( f, 1000 );
        f.removeActor( mob );
      }
      assert( !passage->hidden && !player->hasStatusEffect( 9 ) && !player->hasStatusEffect( 235 ) );
      script.onUpdate( f, 1100 );
      P::Ranks disk;
      assert( P::loadRanks( dir, id, disk ) );
      if( n % 10 )
      {
        assert( player->transferring && player->pos.x == P::Rooms[0].x && f.state == DutyInProgress );
        assert( disk.arm == saved.arm && disk.checkpoint == saved.checkpoint );
        player->transferring = false;
      }
      else
        assert( f.state == DutyFinished && disk.arm == saved.arm + 1 && disk.checkpoint == n );
    }
    script.onLeaveTerritory( f, *player );
  }
  assert( std::filesystem::remove( dir / std::to_string( id ) ) );
}

int main()
{
  namespace fs = std::filesystem;
  const auto dir = fs::temp_directory_path() / ( "palace-test-" + std::to_string( std::random_device{}() ) );
  assert( fs::create_directory( dir ) );
#ifdef _WIN32
  assert( !_wputenv_s( L"XIV_OFFLINE_PALACE_DIR", dir.c_str() ) );
#else
  assert( !setenv( "XIV_OFFLINE_PALACE_DIR", dir.c_str(), 1 ) );
#endif
  assert( P::progressDirectory() == dir );
  P::Ranks loaded;
  assert( !P::saveRanks( dir, 0, { 1, 1 } ) && !P::saveRanks( dir, 5, { 100, 0 } ) );
  assert( P::saveRanks( dir, 1, { 4, 1 } ) && P::saveRanks( dir, 1, { 4, 99 } ) );
  assert( !P::saveRanks( dir, 1, { 3, 99 } ) );
  assert( P::loadRanks( dir, 1, loaded ) && loaded.arm == 4 && loaded.armor == 99 );
  assert( !loaded.checkpoint && !P::saveRanks( dir, 1, { 4, 99, 20 } ) );
  assert( P::saveRanks( dir, 1, { 4, 99, 10 } ) && !P::saveRanks( dir, 1, { 5, 99, 0 } ) );
  assert( !P::saveRanks( dir, 1, { 4, 99, 11 } ) && !P::saveRanks( dir, 1, { 4, 99, 210 } ) );
  assert( P::loadRanks( dir, 0x100000001ull, loaded ) && !loaded.arm && !loaded.armor );
  for( auto invalid : { "Palace1 2 4", "Palace1 3 2 1\n", "Palace1 2 100 0\n", "Palace1 2 2 1\nx" } )
  {
    std::ofstream( dir / "2", std::ios::binary ) << invalid;
    assert( !P::loadRanks( dir, 2, loaded ) && !P::saveRanks( dir, 2, { 99, 99 } ) );
    assert( fs::file_size( dir / "2" ) == std::string( invalid ).size() );
  }
  assertRewards();
  assertTraps();
  assertHazards();
  assertNewTraps();
  assertSets( dir );
  assertItems();
  assertNativeMap();
  ThePalaceoftheDeadFloors110 script;
  Common::offline = false;
  InstanceContent normal;
  script.onInit( normal );
  assert( normal.eobjs.size() == 1 && normal.getEObjByName( "sgvf_w_lvd_b0959" ) && normal.actors.empty() );
  Common::offline = true;
  uint32_t seen = 0;
  for( int attempt = 0; attempt < 256; ++attempt )
  {
    InstanceContent floor;
    auto player = std::make_shared<Entity::Player>();
    player->id = 1;
    floor.players[1] = player;
    auto state = [&]( InstanceContentState next ) {
      auto old = floor.state;
      floor.setState( next );
      script.onStateChange( floor, old, next );
    };
    auto update = [&] { script.onUpdate( floor, 1 ); };
    auto guard = [&] { return floor.getActiveBNpcByEntityId( floor.getCustomVar( P::Guard ) ); };
    script.onInit( floor );
    auto passage = floor.getEObjByName( "PalaceFloorOne_Passage" );
    assert( passage && passage->baseId == 2000139 && !passage->binding && passage->hidden );
    const auto route = floor.getCustomVar( P::Route );
    assert( route < P::RouteCount );
    seen |= 1u << route;
    assertRouteEObjs( floor, route );
    const auto& exit = P::target( route, 3 );
    assert( passage->pos.x == exit.x && passage->pos.y == exit.y && passage->pos.z == exit.z );
    state( DutyInProgress );
    assertLegalTrapSites( floor );
    assert( player->messages.size() == 1 && guard() );
    script.onEnterTerritory( floor, *player, 0, 0, 0 );
    assert( player->messages.size() == 1 );
    for( int run = 0; run < 2; ++run )
    {
      player->pos = passage->pos;
      for( uint32_t i = 0; i < 3; ++i )
      {
        update();
        auto enemy = guard();
        assert( floor.state == DutyInProgress && passage->hidden && enemy && enemy->isAlive() );
        assert( enemy->info->instanceId == 6000101 + i && enemy->hp == 100 + 25 * i );
        auto room = P::target( route, i );
        assert( enemy->pos.x == room.x && enemy->pos.y == room.y && enemy->pos.z == room.z );
        floor.removeActor( enemy );
        enemy->alive = false;
        update();
        assert( guard() && guard() != enemy && floor.getCustomVar( P::Kills ) == i );
        enemy = guard();
        enemy->alive = false;
        update();
        assert( floor.getCustomVar( P::Kills ) == i + 1 && floor.state == DutyInProgress );
        floor.removeActor( enemy );
      }
      assert( !passage->hidden && !guard() && floor.actors.empty() );
      player->alive = false;
      update();
      assert( floor.state == DutyInProgress );
      player->alive = true;
      if( !run )
      {
        state( DutyReset );
        update();
        assert( passage->hidden && !guard() && !floor.getCustomVar( P::Kills ) );
        assert( !floor.getCustomVar( P::TrapSite0 ) && !floor.getCustomVar( P::TrapSite1 ) &&
                !floor.getCustomVar( P::Triggered ) );
        state( DutyInProgress );
        assertLegalTrapSites( floor );
        assertRouteEObjs( floor, route );
        assert( player->messages.back().find( "Retry:" ) == 0 && floor.getCustomVar( P::Route ) == route );
      }
    }
    player->connected = false;
    update();
    player->connected = true;
    player->transferring = true;
    update();
    player->transferring = false;
    player->loading = true;
    update();
    player->loading = false;
    floor.bound = false;
    update();
    floor.bound = true;
    player->pos.y += 4.1f;
    update();
    assert( floor.state == DutyInProgress );
    player->pos = passage->pos;
    player->pos.x += 4.f;
    if( attempt == 255 )
    {
      floor.setCustomVar( P::Arm, 5 );
      floor.setCustomVar( P::Armor, 2 );
      floor.setCustomVar( P::Steel, 3 );
    }
    update();
    assert( floor.state == DutyFinished );
    const auto count = player->messages.size();
    update();
    assert( player->messages.size() == count );
  }
  assert( seen == ( 1u << P::RouteCount ) - 1 );

  {
    constexpr uint32_t SeenRoomsVar = 6000103;
    InstanceContent retry;
    auto player = std::make_shared<Entity::Player>();
    player->id = 1;
    retry.players[ 1 ] = player;
    script.onInit( retry );
    const auto route = retry.getCustomVar( P::Route );
    auto transition = [&]( InstanceContentState next ) {
      auto previous = retry.getState();
      retry.setState( next );
      script.onStateChange( retry, previous, next );
    };
    transition( DutyInProgress );
    assertLegalTrapSites( retry );
    assert( retry.getCustomVar( P::Arm ) == 5 && retry.getCustomVar( P::Armor ) == 2 &&
            !retry.getCustomVar( P::Steel ) && !retry.getCustomVar( P::Opened ) );
    uint32_t other = 1;
    while( other < 8 && std::find( P::Routes[ route ], P::Routes[ route ] + P::GuardCount + 2, other ) !=
                          P::Routes[ route ] + P::GuardCount + 2 )
      ++other;
    assert( other < 8 );
    // Entry is recorded; a non-active room center leaves discovery at room 0.
    player->pos = { P::Rooms[ other ].x, P::Rooms[ other ].y, P::Rooms[ other ].z };
    script.onUpdate( retry, 1 );
    assert( retry.getCustomVar( SeenRoomsVar ) == 1u );
    // Walking through an active route center records just that room.
    const uint32_t room = P::Routes[ route ][ 2 ];
    float cx, cz;
    P::roomCenter( room, cx, cz );
    player->pos = { cx, P::Rooms[ room ].y, cz };
    script.onUpdate( retry, 1 );
    assert( retry.getCustomVar( SeenRoomsVar ) == ( 1u | ( 1u << room ) ) );
    retry.setCustomVar( P::RewardBase + 1, P::Arm );
    retry.setCustomVar( P::RewardBase + 2, P::Strength );
    P::openCoffer( retry, P::Rooms[ 0 ], 1 );
    assert( retry.getCustomVar( P::Arm ) == 6 );
    assert( retry.getEObjByName( P::cofferName( 1 ) )->hidden );
    assert( retry.getEObjByName( P::cofferName( 1 ) )->animation == 8 );
    P::collect( retry, 2 );
    P::usePomander( retry, "strength", 1 );
    // Retry clears discovered rooms and starts again from entry.
    transition( DutyReset );
    assert( !retry.getEObjByName( P::cofferName( 1 ) )->hidden &&
            !retry.getCustomVar( P::Opened ) && !retry.getCustomVar( P::Arm ) &&
            !retry.getCustomVar( P::StrengthUntil ) );
    assert( retry.getCustomVar( SeenRoomsVar ) == 0 );
    assert( !retry.getCustomVar( P::TrapSite0 ) && !retry.getCustomVar( P::TrapSite1 ) );
    player->pos = { P::Rooms[ 0 ].x, P::Rooms[ 0 ].y, P::Rooms[ 0 ].z };
    transition( DutyInProgress );
    assertLegalTrapSites( retry );
    assert( retry.getCustomVar( SeenRoomsVar ) == 0 );
    assert( retry.getEObjByName( P::cofferName( 1 ) )->animation == 2 );
    assert( retry.getCustomVar( P::Arm ) == 5 && retry.getCustomVar( P::Armor ) == 2 );
    retry.setCustomVar( P::RewardBase + 1, P::Arm );
    P::openCoffer( retry, P::Rooms[ 0 ], 1 );
    assert( retry.getCustomVar( P::Arm ) == 6 );
    script.onUpdate( retry, 1 );
    assert( retry.getCustomVar( SeenRoomsVar ) == 1u );
    assert( player->messages.back().find( "Retry: " ) == 0 );
    script.onLeaveTerritory( retry, *player );
    assert( P::loadRanks( dir, player->getCharacterId(), loaded ) && loaded.arm == 5 && loaded.armor == 2 );
  }

  InstanceContent abort;
  Entity::Player leaving;
  script.onInit( abort );
  script.onStateChange( abort, Created, DutyInProgress );
  assert( abort.actors.size() == 1 );
  script.onLeaveTerritory( abort, leaving );
  assert( abort.actors.empty() );
  fs::remove( dir / "1" );
  fs::remove( dir / "2" );
  fs::remove( dir / "4294967297" );
  assert( fs::remove( dir ) );
  return 0;
}
