package io.github.pes13recomp;

import android.os.Bundle;
import android.view.WindowManager;

import org.libsdl.app.SDLActivity;

/** SDL's activity with this port's libraries. libmain.so is the game (port/). */
public class PESActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        // The NDK's shared C++ runtime first: libSDL2.so and libmain.so need it.
        return new String[] { "c++_shared", "SDL2", "main" };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }
}
