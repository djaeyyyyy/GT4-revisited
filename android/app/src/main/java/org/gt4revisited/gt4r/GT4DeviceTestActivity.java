package org.gt4revisited.gt4r;

import org.gt3revisited.gt3r.DeviceTestActivity;

/**
 * The device test (the engine's src/render/device_test.h): the game started again in a process of its own
 * (android:process ":devicetest"), with the test's arguments from GT3Activity.startDeviceTest. It measures, showing the
 * scene it measures, silent, writes its result file and ends; a driver that crashes or hangs there takes only this
 * process down.
 */
public class GT4DeviceTestActivity extends GT4Activity {
    @Override
    protected String[] getArguments() {
        return DeviceTestActivity.arguments(getIntent());
    }
}
