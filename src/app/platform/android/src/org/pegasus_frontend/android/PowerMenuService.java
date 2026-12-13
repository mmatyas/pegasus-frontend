// Pegasus Frontend
// Copyright (C) 2026  Esteban (MisterE88)
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <http://www.gnu.org/licenses/>.


package org.pegasus_frontend.android;

import android.accessibilityservice.AccessibilityService;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.os.Build;
import android.provider.Settings;
import android.util.Log;
import android.view.accessibility.AccessibilityEvent;


// Opens Android's power menu (Power off / Restart) when a theme asks
// (api.device.openPowerMenu()). An app can't turn the device off or restart
// it without root or system rights; an accessibility service may show the
// power menu, as holding the power button does, and the user chooses there.
// Off until turned on in Android's Accessibility settings.
//
// It does nothing else: it asks for no events (res/xml/power_menu_service.xml:
// no event types, no window content, no gestures or keys), and
// onAccessibilityEvent is never called with anything.
public class PowerMenuService extends AccessibilityService {
    private static final String TAG = "Pegasus";
    private static volatile PowerMenuService s_running = null;

    @Override
    protected void onServiceConnected() {
        super.onServiceConnected();
        s_running = this;
        Log.i(TAG, "Power menu service: on");
    }

    @Override
    public boolean onUnbind(Intent intent) {
        s_running = null;
        Log.i(TAG, "Power menu service: off");
        return super.onUnbind(intent);
    }

    @Override
    public void onDestroy() {
        if (s_running == this)
            s_running = null;
        super.onDestroy();
    }

    // onAccessibilityEvent and onInterrupt are abstract in AccessibilityService,
    // so they must be overridden; there is no parent implementation to call.
    // This service asks for no events, so neither has anything to do.
    @Override
    public void onAccessibilityEvent(AccessibilityEvent event) {
    }

    @Override
    public void onInterrupt() {
    }


    /// true: turned on in Accessibility settings and running
    public static boolean isOn() {
        return s_running != null;
    }

    /// Opens the power menu when the service is on (returns true). When it's
    /// off, opens Android's Accessibility settings instead (returns false).
    public static boolean open(Context context) {
        final PowerMenuService service = s_running;
        if (service != null) {
            final boolean opened = service.performGlobalAction(GLOBAL_ACTION_POWER_DIALOG);
            Log.i(TAG, "Power menu: " + (opened ? "opened" : "Android didn't open it"));
            if (opened)
                return true;
        }
        Log.i(TAG, "Power menu: the service is off, opening Accessibility settings");
        openSettings(context);
        return false;
    }

    private static void openSettings(Context context) {
        if (context == null)
            return;
        // Android 13+: straight to Pegasus's own entry
        if (Build.VERSION.SDK_INT >= 33) {
            try {
                final Intent details = new Intent("android.settings.ACCESSIBILITY_DETAILS_SETTINGS");
                details.putExtra(Intent.EXTRA_COMPONENT_NAME,
                    new ComponentName(context, PowerMenuService.class).flattenToString());
                details.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                context.startActivity(details);
                return;
            }
            catch (Exception e) {
                Log.w(TAG, "Power menu: couldn't open Pegasus's accessibility entry, opening the list (" + e + ")");
            }
        }
        try {
            final Intent list = new Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS);
            list.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            context.startActivity(list);
        }
        catch (Exception e) {
            Log.w(TAG, "Power menu: couldn't open Accessibility settings (" + e + ")");
        }
    }
}
