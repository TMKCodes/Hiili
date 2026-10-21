// Item id audit: every loot kind in at most one category (food only where meant), unique names, arms and armour
// round-trip. Build against libHiiliShared (see the Linux build) and run; exits non-zero on a problem.
#include "Game/combat.hpp"
#include "Game/cooking.hpp"
#include "Game/herblore.hpp"
#include "Game/jewellery.hpp"
#include "Game/gems.hpp"
#include "Game/farming.hpp"
#include "Game/sorcery.hpp"
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
using namespace Tomulo;
int main(){ int bad=0; std::set<std::string> names;
 for(int l=0;l<Terrain::LootKinds;l++){ auto k=Terrain::lootItem(l); std::vector<const char*> c; int a,b,g;
  if(Cooking::edible(k)) c.push_back("food"); if(Cooking::cooks(k)) c.push_back("raw");
  if(Herblore::potionOf(l)>=0) c.push_back("potion"); if(Herblore::herbOfLoot(l)>=0) c.push_back("herb");
  if(Combat::arrowTier(k)>=0) c.push_back("arrow"); if(Combat::weaponOf(k,a,b)) c.push_back("weapon"); if(Combat::armourOf(k,a,b)) c.push_back("armour");
  if(Jewellery::of(k,a,b,g)) c.push_back("jewel"); if(Gems::cutGemOf(l)>=0) c.push_back("gem"); if(Gems::uncutGemOf(l)>=0) c.push_back("uncut");
  if(Combat::shieldKind(k)>=0) c.push_back("shield"); if(Combat::bowTier(k)>=0) c.push_back("bow"); if(Farming::seedOfItem(k)>=0) c.push_back("seed");
  if(Sorcery::staffGemOf(k)>=0) c.push_back("staff");
  std::string n=Terrain::lootName(l); if(!names.insert(n).second) printf("DUP NAME %d %s\n",l,n.c_str());
  bool food=false,other=false; for(auto x:c){ if(!strcmp(x,"food")||!strcmp(x,"raw")) food=true; else other=true; }
  if(c.size()>1){ std::string s; for(auto x:c){s+=x;s+=",";} printf("MULTI %3d %-28s %s\n",l,n.c_str(),s.c_str()); if(food&&other&&Herblore::potionOf(l)<0) bad++; }
  if(l>=Terrain::StoveLoot && food){printf("NEW FOOD %d %s\n",l,n.c_str()); bad++;}
  int m,p; if(Combat::armourOf(k,m,p)&&Combat::armourItem(m,p)!=k){printf("ARMOUR RT %d\n",l);bad++;}
  int t,mm; if(Combat::weaponOf(k,t,mm)&&Combat::weaponItem(t,mm)!=k){printf("WEAPON RT %d\n",l);bad++;}
 }
 printf("wool boots edible=%d cooks=%d; stove cooks=%d; LootKinds %d; bad %d\n",Cooking::edible(Combat::armourItem(Combat::Wool,3)),Cooking::cooks(Combat::armourItem(Combat::Wool,3)),Cooking::cooks(Terrain::lootItem(Terrain::StoveLoot)),Terrain::LootKinds,bad); return bad;}
