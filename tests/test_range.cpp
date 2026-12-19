#include "day_core.h"
#include <cassert>
#include <nlohmann/json.hpp>
using namespace daycounter;
using nlohmann::json;
int main() {
    Config c;
    assert(!c.rangeMode);
    for (int i=0;i<=1001;++i) {
        auto d=fromTime(24000LL*i+23999).value();
        assert(d.number==i);
        auto single="DAY "+std::to_string(i);
        assert(displayDays(i,c).label()==single);
        auto on=adjust(c,Setting::RangeMode,1);
        int start=i/10*10;
        auto expected=i==start?single:"DAY "+std::to_string(start+1)+" - "+std::to_string(start+9);
        assert(displayDays(i,on).label()==expected);
        assert(rasterStyle(on,i).color==(i==start?0xff0000u:0xffffffu));
        assert(adjust(on,Setting::RangeMode,-1)==c);
    }
    c.family=Family::from("Test"); c.x=13; c.scale=1.5f;
    auto on=adjust(c,Setting::RangeMode,1);
    assert(adjust(on,Setting::RangeMode,-1)==c);
    assert(adjust(on,Setting::Scale,1).rangeMode);
    assert(displayDays(11,on)==displayDays(12,on));
    assert(displayDays(11,on)!=displayDays(1,on));
    assert(displayDays(6,on)!=displayDays(6,c));
    assert(displayDays(INT64_MAX,on).label()=="DAY 9223372036854775801 - 9223372036854775807");
    on.milestoneInterval=5; on.milestonesEnabled=false;
    assert(displayDays(6,on).label()=="DAY 6 - 9");
    assert(displayDays(5,on).label()=="DAY 5" && colorFor(5,on)==on.baseColor);
    on.milestoneInterval=1;
    assert(displayDays(6,on).label()=="DAY 6");
    for(auto bad:{"{}","{\"rangeMode\":null}","{\"rangeMode\":1}","{\"rangeMode\":\"true\"}"}) {
        auto j=json::parse(bad);
        j["appearance"]={{"font","sage"}};
        assert(normalizeRangeMode(j) && j["rangeMode"]==false);
        j["rangeMode"]=true;
        auto saved=json::parse(j.dump());
        assert(!normalizeRangeMode(saved) && saved["rangeMode"]==true && saved["appearance"]["font"]=="sage");
    }
}
