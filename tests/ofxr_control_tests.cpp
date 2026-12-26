#include "../fc5vr/src/FarCry5/FarCry5OfxrControl.h"
#include <cassert>
#include <string_view>

using namespace fc5::ofxr;
using namespace std::literals;

int main() {
    OfxrControlSnapshot s;
    assert(label(status(s))=="Bridge not loaded"sv);
    assert(metrics(s).find("Headset Hz  N/A")!=std::string::npos);
    s.loaded=true;
    assert(status(s)==Status::Starting);
    s.connected=true;
    assert(status(s)==Status::Starting);
    s.revision=s.applied=2;
    assert(status(s)==Status::Disabled);
    s.enabled=true;
    assert(status(s)==Status::Applied && label(status(s))=="Applied"sv);
    s.ready=true;
    assert(status(s)==Status::Applied);
    s.generating=true;
    assert(status(s)==Status::Applied);
    ++s.revision;
    assert(status(s)==Status::Starting);
    s.applied=s.revision;
    s.pending=true;
    assert(status(s)==Status::Starting);
    s.pending=false; s.error=true;
    assert(status(s)==Status::Error);
    s.error=false;
    s.connected=false;
    assert(status(s)==Status::Starting);
    s.connected=true;
    s.real=36;
    const auto missing=metrics(s);
    assert(missing.find("36.0   (27.8 ms)")!=std::string::npos);
    assert(missing.find("Generated FPS  N/A")!=std::string::npos);
    assert(missing.find("Output FPS  N/A")!=std::string::npos);
    assert(missing.find("72")==std::string::npos);
    s.generated=29.2f; s.output=64.7f; s.hz=90;
    assert(metrics(s)=="Real Game FPS  36.0   (27.8 ms)\nOFXR Generated FPS  29.2\nOFXR Output FPS  64.7\nHeadset Hz  90.0\nFrame Gen  Applied");
    s.real=0; s.generated=0;
    assert(metrics(s).find("(N/A ms)")!=std::string::npos);
    assert(metrics(s).find("Generated FPS  0.0")!=std::string::npos);
    assert(std::string_view(warning(Runtime::VDXR)).find("VD SSW")!=std::string_view::npos);
    assert(std::string_view(warning(Runtime::SteamVR)).find("Motion Smoothing")!=std::string_view::npos);
    assert(std::string_view(warning(Runtime::Unknown)).find("other runtime")!=std::string_view::npos);
    Acknowledgement ack{Runtime::VDXR,true};
    assert(ack.acknowledged(Runtime::VDXR) && !ack.acknowledged(Runtime::SteamVR));
    assert(status(s)==Status::Applied && s.runtime==Runtime::Unknown);
    assert(overlay(true).position==6 && overlay(true).numeric==L"6"sv);
    assert(overlay(false).position==0 && overlay(false).numeric==L"0"sv);
    std::puts("ofxr_control_tests passed");
}
