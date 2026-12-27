package org.gt4revisited.gt4r;

import org.gt3revisited.gt3r.GT3Activity;

/** GT4 Revisited's activity on the shared engine's SDL activity. */
public class GT4Activity extends GT3Activity {
    @Override
    protected String joinLinkScheme() {
        return "gt4r";
    }

    @Override
    protected Class<?> deviceTestActivity() {
        return GT4DeviceTestActivity.class;
    }
}
