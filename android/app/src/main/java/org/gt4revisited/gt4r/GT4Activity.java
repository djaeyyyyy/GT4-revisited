package org.gt4revisited.gt4r;

import org.gt3revisited.gt3r.GT3Activity;

/**
 * GT4 Revisited's activity. Everything it does is the shared engine's activity code (SDL's
 * activity with libmain.so, the disc picker's lasting access, the save folder, the user data
 * folder in the Files app, display cutouts, join links), which the game's native code calls by name.
 */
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
