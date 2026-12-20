// SPDX-License-Identifier: GPL-2.0-or-later
#include "streaming.h"
#include <stdexcept>
using namespace streaming;
int main(){
    const auto a=gameId("n64","game");
    if(a.size()!=64||a==gameId("n6","4game")||a==gameId("saturn","game"))return 1;
    std::vector<Tile> games;
    for(int i=0;i<10;i++)
        games.push_back({gameId("n64",std::to_string(i)),std::to_string(i),"",i,i%2==0});
    auto recent=selectTiles(games,"recent");
    if(recent.size()!=6||recent.front().played!=9||recent.back().played!=4)return 2;
    games.push_back(games.front());
    if(selectTiles(games,"favourites").size()!=5)return 3;
    if(!selectTiles(games,"none").empty() || !selectTiles(games,"unsupported").empty())return 4;
    games={{a,"$title\n","",0,true}};
    if(!selectTiles(games,"recent").empty() || selectTiles(games,"favourites")[0].name!=" title ")return 5;
    games[0].name=std::string(79,'b')+"\xc3\xa9";
    if(selectTiles(games,"favourites")[0].name.size()!=79)return 6;
    return 0;
}
