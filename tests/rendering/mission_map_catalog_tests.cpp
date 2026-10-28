// SPDX-License-Identifier: GPL-3.0-only
#include "../../viewer/examples/mission_host.hpp"
#include <set>
#include <iostream>
using namespace skate3;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(){try{
 const auto path=std::filesystem::path(SKATE3_MISSION_BUNDLE);const auto catalog=missions::Catalog::read(path);
 viewer::host::MissionHost host(path,"film_univ_05","DIST_University",true);assets::ChallengeMapModel model;host.populate_map(model);
 require(model.listings.size()==3,"Missing map categories");require(model.listings[0].items[0].children.size()==16,"Missing city career spots");require(model.listings[2].items.size()==7&&model.listings[2].items[0].text==u"Downtown District","Locations districts not in retail listing order (Downtown first, seven groups packed)");require(model.listings[2].items[2].text==u"University District","Missing district submenu");require(model.listings[2].items[2].children.size()==10,"Missing authored University map teleports");for(const auto& [index,count]:std::vector<std::pair<int,std::size_t>>{{0,14},{1,12},{3,1},{4,8},{5,2},{6,1}})require(model.listings[2].items[static_cast<std::size_t>(index)].children.size()==count,"Packed district location count differs from the retail tab (14/12/10/1/8/2/1)");
 std::set<std::u16string> titles;
 for(const auto& row:model.listings[0].items[0].children){require(titles.insert(row.text).second,"Duplicate spot destination");const auto* m=catalog.find(row.mission_id);require(m&&m->start,"Unresolved spot destination");require(row.can_sign_up==(row.can_travel&&!m->owned_objectives.empty()),"Invented signup support");viewer::host::MissionHost district_host(path,row.mission_id,m->district,true);const auto point=district_host.teleport_to(row.mission_id);require(point[0]==(*m->start)[12]&&point[1]==(*m->start)[13]&&point[2]==(*m->start)[14],"Wrong spot locator");
  if(row.can_sign_up){district_host.map_signup(row.mission_id);require(district_host.modal()&&district_host.definition().id==row.mission_id,"Map signup opened wrong mission");district_host.input(0,false,true,false,false);require(!district_host.modal()&&district_host.definition().id==row.mission_id,"Map acceptance lost mission");}
 }
 const auto& locations=model.listings[2].items[2].children;
 require(locations.size()==catalog.locations.size(),"Map location dropped");
 require(std::is_sorted(locations.begin(),locations.end(),[](const auto& a,const auto& b){return a.text<b.text;}),"Location display order regressed");
 missions::CareerProgression career(catalog);
 require(career.available("ftl_univ_02")&&career.available("tut_sksc_01"),"Original starting activations missing");
 require(!career.available("photo_univ_08")&&!career.available("film_univ_05"),"Later opening challenges unlocked at startup");
 require(!career.complete("photo_univ_08"),"Locked challenge accepted completion");
 require(career.complete("ftl_univ_02")&&career.available("photo_univ_08")&&!career.available("film_univ_05"),"PCU completion activated wrong next mission");
 require(!career.complete("ftl_univ_02"),"Completion action fired twice");
 require(career.complete("photo_univ_08")&&career.available("film_univ_05"),"Photo completion did not activate opening film");
 viewer::host::MissionHost new_career(path,"film_univ_05");assets::ChallengeMapModel opening;new_career.populate_map(opening);
 std::set<std::string> opening_ids;
 for(const auto& category:opening.listings[0].items)for(const auto& row:category.children)opening_ids.insert(row.mission_id);
 require(opening_ids==std::set<std::string>{"ftl_univ_02","tut_sksc_01"},"New career still exposes the content browser");
 require(new_career.definition().id=="ftl_univ_02","Locked inspection mission bypassed career spawn");
 bool rejected=false;try{new_career.map_signup("film_univ_05");}catch(const std::runtime_error&){rejected=true;}
 require(rejected,"Locked mission bypassed signup admission");
 // Classification must follow original source predicates, including tag exclusions.
 for(const auto& id:{"film_univ_03","photo_univ_07","film_univ_05","photo_univ_08"}){
  const auto* mission=catalog.find(id);require(mission,"Missing classification fixture");
  const bool pro=std::find(mission->map_tags.begin(),mission->map_tags.end(),"Pro")!=mission->map_tags.end();
  for(const auto& filter:catalog.map_filters){
   if(filter.id!="pro"&&filter.id!="gettingstarted"&&filter.id!="film"&&filter.id!="photo")continue;
   const auto result=missions::evaluate_map_filter(*mission,filter);
   require(result.error.empty()&&result.value.has_value(),"Original map filter failed");
   const bool expected=filter.id==(pro?"pro":"gettingstarted");
   require(*result.value==expected,"Pro/GettingStarted leaked into ordinary Film/Photo");
  }
 }
 for(const auto& location:catalog.locations){const auto point=host.teleport_to(location.id);require(point==missions::Point{location.transform[12],location.transform[13],location.transform[14]},"Wrong FE teleport locator");require(!host.modal(),"Teleport opened a challenge signup");}
 std::cout<<"PASS: 16 city career spots, 10 University FE locations, original destinations and supported map signup/accept\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
