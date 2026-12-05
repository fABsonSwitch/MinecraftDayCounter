#include "CinematicLayout.h"
#include <cassert>
#include <cmath>
int main(){auto p=cs_compat::bottomCenter(1920,1080,200,40);assert(p.x==860);assert(std::abs(p.y-1007.6f)<.01f);auto q=cs_compat::bottomCenter(100,50,150,80);assert(q.x==0&&q.y==0);}
