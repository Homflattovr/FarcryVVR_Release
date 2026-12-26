#include "../fc5vr/src/FarCry5/FarCry5InputFilter.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <thread>

using namespace fc5::desktop;

int main() {
    constexpr auto vr=decide({true,true,true,Wear::Worn});
    constexpr auto desk=decide({true,false,false,Wear::Removed,false,false,true});
    constexpr auto released=decide({false,true,true,Wear::Worn});
    static_assert(desk.reason==Reason::Desktop && !desk.allow_vr_mouse_aim);
    static_assert(classify(DI8DEVTYPE_KEYBOARD|0x10000)==Device::Keyboard);
    static_assert(classify(DI8DEVTYPE_MOUSE)==Device::Mouse);
    for (auto kind : {Device::Keyboard,Device::Mouse,classify(DI8DEVTYPE_GAMEPAD),classify(DI8DEVTYPE_JOYSTICK)}) {
        for (auto a : {vr,desk,released}) {
            const bool gate=a.reason==Reason::Background && kind!=Device::Other;
            for (DWORD bytes : {256u,16u,20u,64u}) {
                std::array<BYTE,257> keys;
                keys.fill(0x84);
                bool valid=kind==Device::Keyboard ? bytes==256 : bytes==16 || bytes==20;
                assert(filter_state(kind,a,bytes,keys.data())==(gate && valid));
                for (size_t i=0;i<keys.size();++i)
                    assert(keys[i]==((gate && valid && i<bytes) ? 0 : 0x84));
            }
            for (DWORD stride : {16u,19u,24u,33u}) {
                std::array<BYTE,33*5> packet;
                packet.fill(0xcd);
                DWORD offsets[]{DIMOFS_BUTTON0,DIMOFS_BUTTON7,DIMOFS_X,DIMOFS_Y,DIMOFS_Z};
                DWORD values[]{0x80,0x01,42,0xffffff80,120};
                for (unsigned i=0;i<5;++i) {
                    std::memcpy(&packet[stride*i],&offsets[i],4);
                    std::memcpy(&packet[stride*i+4],&values[i],4);
                }
                auto expected=packet;
                if (gate) {
                    for (unsigned i=0;i<5;++i)
                        if ((values[i]&0x80) || (kind==Device::Mouse && i>=2))
                            std::memset(&expected[stride*i+4],0,4);
                }
                assert(!filter_data(kind,a,8,packet.data(),5,5));
                assert(!filter_data(kind,a,stride,nullptr,5,5));
                assert(!filter_data(kind,a,stride,packet.data(),5,4));
                assert(filter_data(kind,a,stride,packet.data(),5,5)==gate);
                assert(packet==expected);
            }
        }
    }
    Callers callers;
    int address[70]{};
    auto record=[&]{ for (int& v:address) callers.record(&v); };
    std::thread a(record), b(record);
    a.join(); b.join();
    for (unsigned i=0;i<Callers::capacity;++i) assert(callers.next()==&address[i]);
    record();
    assert(!callers.next());
    std::puts("DirectInput policy, stride and caller tests passed");
}
