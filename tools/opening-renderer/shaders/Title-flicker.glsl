// Measured from the 30 fps launch clip. Two dips under the crackles.
float titleLight(float f){
    if(f<55.8)return 0.;
    if(f<57.8)return 1.;
    if(f<59.8)return .25;
    if(f<60.8)return 1.;
    if(f<65.8)return .55;
    return 1.;
}
