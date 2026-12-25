#include "Ember/VillageLife.h"
namespace Village
{
FString Advice(ERole Role, bool bRation, float Heat, int32 Meals, bool bKnown, int32 Trust)
{
    const bool bShort = bRation || Meals < 4;
    const bool bCold = Heat < 35.f;

    if (bCold) return TEXT("炉火快熄了，能从蓝棚带袋煤来吗？");
    if (!bKnown)
    {
        switch (Role)
        {
        case ERole::Courier: return TEXT("第一次来？跟着我走，蓝棚就在左边。");
        case ERole::Miner: return TEXT("矿口碎石多，走我踩过的路。");
        case ERole::Guard: return TEXT("过了钟楼就是矿区。小心脚下。");
        case ERole::Trader: return TEXT("蓝棚下有煤，炉火靠大伙儿添。");
        default: return TEXT("生面孔啊，先歇歇脚再走。");
        }
    }

    if (Trust > 6)
    {
        return bShort ? TEXT("粮食紧巴，劳您搭手收一收") : TEXT("老熟人，今儿火旺，别客气");
    }

    if (Trust > 2)
    {
        return bShort ? TEXT("今年收成差，能帮割点谷吗") : TEXT("又见着你啦，烤烤火暖暖");
    }

    if (bShort)
    {
        return TEXT("锅快空了。能去金色麦田割点麦子吗？");
    }

    return TEXT("回来啦，火边坐，添根柴");
}
}
