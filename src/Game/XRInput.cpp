#pragma once

#include <jni.h>
#include <BNM/Loading.hpp>
#include <BNM/UnityStructures.hpp>
#include <BNM/Method.hpp>
#include <BNM/Field.hpp>
#include <BNM/Property.hpp>
#include <BNM/FieldBase.hpp>
#include <BNM/MethodBase.hpp>
#include <BNM/PropertyBase.hpp>
#include <BNM/UserSettings/GlobalSettings.hpp>
#include <BNM/ClassesManagement.hpp>
#include <Internals.hpp>
#include <BNM/UserSettings/GlobalSettings.hpp>
#include <BNM/Class.hpp>
#include <BNM/Field.hpp>
#include <BNM/Method.hpp>
#include <BNM/Property.hpp>
#include <BNM/Operators.hpp>
#include <BNM/BasicMonoStructures.hpp>
#include <BNM/ComplexMonoStructures.hpp>
#include <BNM/ClassesManagement.hpp>
#include <algorithm>
#include <cmath>
#include <BNM/UnityStructures/Vector2.hpp>
#include <XRInput.hpp>


using namespace std;
using namespace BNM;
using namespace BNM::Structures;
using namespace BNM::Structures::Unity;
using namespace BNM::UnityEngine;
using namespace BNM::IL2CPP;

std::string XRInput::BoolFeatureToString(BoolFeature feat) {
    switch (feat) {
        case PrimaryButton: return "PrimaryButton";
        case PrimaryTouch: return "PrimaryTouch";
        case SecondaryButton: return "SecondaryButton";
        case SecondaryTouch: return "SecondaryTouch";
        case GripButton: return "GripButton";
        case TriggerButton: return "TriggerButton";
        case MenuButton: return "MenuButton";
        case Primary2DAxisClick: return "Primary2DAxisClick";
        case Primary2DAxisTouch: return "Primary2DAxisTouch";
        case Secondary2DAxisClick: return "Secondary2DAxisClick";
        case Secondary2DAxisTouch: return "Secondary2DAxisTouch";
        default: return "Unknown";
    }
}

std::string XRInput::FloatFeatureToString(FloatFeature feat) {
    switch (feat) {
        case Trigger: return "Trigger";
        case Grip: return "Grip";
        default: return "Unknown";
    }
}

std::string XRInput::Vector2FeatureToString(Vector2Feature feat) {
    switch (feat) {
        case Primary2DAxis: return "Primary2DAxis";
        case Secondary2DAxis: return "Secondary2DAxis";
        default: return "Unknown";
    }
}


namespace {
    Class& Devices() {
        static Class type("UnityEngine.XR", "InputDevices");
        return type;
    }

    BNM::Types::ulong DeviceId(Controller con) {
        static Method<InputDevice> method = Devices().GetMethod("GetDeviceAtXRNode", 1);
        return method(con == CLeft ? 4 : 5).m_DeviceId;
    }

    template <typename T>
    struct Reader {
        using Native = bool (*)(BNM::Types::ulong, Mono::String*, T*);
        Method<bool> managed;
        Native native = nullptr;

        explicit Reader(const char* name) {
            managed = Devices().GetMethod(name, 3);
            if (!managed.IsValid()) native = (Native) BNM::GetExternMethod(std::string("UnityEngine.XR.InputDevices::") + name);
        }

        T Read(Controller con, const std::string& feature, T value) {
            const T fallback = value;
            bool found = false;
            if (managed.IsValid()) found = managed(DeviceId(con), CreateMonoString(feature), &value);
            else if (native) found = native(DeviceId(con), CreateMonoString(feature), &value);
            return found ? value : fallback;
        }
    };
}

bool XRInput::GetBoolFeature(BoolFeature feature, Controller con) {
    static Reader<bool> reader("TryGetFeatureValue_bool");
    return reader.Read(con, BoolFeatureToString(feature), false);
}

float XRInput::GetFloatFeature(FloatFeature feature, Controller con) {
    static Reader<float> reader("TryGetFeatureValue_float");
    return reader.Read(con, FloatFeatureToString(feature), .0f);
}

Vector2 XRInput::GetVector2Feature(Vector2Feature feature, Controller con) {
    static Reader<Vector2> reader("TryGetFeatureValue_Vector2f");
    return reader.Read(con, Vector2FeatureToString(feature), Vector2::zero);
}

void XRInput::SendHapticImpulse(Controller con, float amp, float dur) {
    static Method<void> managed = Devices().GetMethod("SendHapticImpulse", 4);
    static auto native = managed.IsValid() ? nullptr
                         : (void (*)(BNM::Types::ulong, uint, float, float)) BNM::GetExternMethod("UnityEngine.XR.InputDevices::SendHapticImpulse");
    if (managed.IsValid()) managed(DeviceId(con), 0u, amp, dur);
    else if (native) native(DeviceId(con), 0u, amp, dur);
}
