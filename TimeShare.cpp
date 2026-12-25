namespace GOTHIC_ENGINE {
    // Sleeping: when a player sleeps (or the time jumps in any other way) the time and day they end
    // up at become everybody's time.
    //
    // The host used to send only its hour and minute once a minute and everyone followed it, so a
    // friend who slept until the evening was set back to the host's morning within a minute, and
    // the day number was never shared. Now every copy watches its own game time; when it moves by
    // more than a few game minutes in a second (a sleep, or anything else that skips time) and has
    // come to rest, the copy sends day, hour and minute (TIME_SET). The host applies a friend's
    // time and everybody else follows (client packets are relayed). While a jump is going on, the
    // host's regular time packet is ignored (TimeShareBusy), so it cannot undo a sleep in progress.
    //
    // Config "timeShare" (default true).

    static bool TimeConfigRead = false;
    static bool TimeShareOn = true;
    static long long TimeLastCheckMs = 0;
    static long long TimeLastAbs = -1;       // game minutes since day 0
    static bool TimeJumping = false;
    static long long TimeJumpLastMoveMs = 0;
    static long long TimeIgnoreUntilMs = 0;  // after loads and applied times

    static long long TimeAbsNow() {
        int d, h, m;
        ogame->GetTime(d, h, m);
        return (long long)d * 1440 + h * 60 + m;
    }

    bool TimeShareBusy() {
        return TimeJumping;
    }

    // the host's regular time packet moved the clock: not a jump to report
    void TimeShareNoteApplied() {
        if (ogame) {
            TimeLastAbs = TimeAbsNow();
        }
        TimeIgnoreUntilMs = CurrentMs + 1000;
    }

    void TimeShareReset() {
        TimeLastAbs = -1;
        TimeJumping = false;
        TimeIgnoreUntilMs = CurrentMs + 5000;
    }

    void TimeShareLoop() {
        if (!TimeConfigRead) {
            TimeConfigRead = true;
            TimeShareOn = CoopConfig.value("timeShare", true);
        }
        if (!TimeShareOn || (!ServerThread && !ClientThread) || IsCoopPaused || IsLoadingLevel || !player || !ogame) {
            TimeLastAbs = -1;
            TimeJumping = false;
            return;
        }
        if (CurrentMs - TimeLastCheckMs < 250) {
            return;
        }
        long long step = TimeLastCheckMs ? CurrentMs - TimeLastCheckMs : 250;
        TimeLastCheckMs = CurrentMs;

        long long now = TimeAbsNow();
        if (TimeLastAbs < 0 || CurrentMs < TimeIgnoreUntilMs) {
            TimeLastAbs = now;
            return;
        }
        // normal play is about 0.4 game minutes a second; a sleep moves hours
        long long delta = now - TimeLastAbs;
        TimeLastAbs = now;
        if (delta > 8 || delta < -8) {
            TimeJumping = true;
            TimeJumpLastMoveMs = CurrentMs;
        }
        else if (TimeJumping && CurrentMs - TimeJumpLastMoveMs > 1500) {
            TimeJumping = false;
            int d, h, m;
            ogame->GetTime(d, h, m);
            json j;
            j["type"] = TIME_SET;
            j["id"] = std::string(MyselfId.ToChar());
            j["d"] = d;
            j["h"] = h;
            j["m"] = m;
            ReadyToSendJsons.enqueue(j);
            json t = j;
            t["event"] = "time_jump_sent";
            WorldTestLog(t);
        }
        (void)step;
    }

    // Called on the main thread from ProcessCoopPacket for TIME_SET packets of other players.
    void TimeShareApply(json& e) {
        if (!TimeShareOn || !ogame || !player || TimeJumping) {
            return;
        }
        int d = e.value("d", 0), h = e.value("h", 0), m = e.value("m", 0);
        ogame->SetTime(d, h, m);
        rtnMan->RestartRoutines();
        TimeLastAbs = TimeAbsNow();
        TimeIgnoreUntilMs = CurrentMs + 2000;
        json t = e;
        t["event"] = "time_applied";
        WorldTestLog(t);
    }

    // test hook (autotest poke "settime"): jumps to the given hour of the next day, the way the end of
    // a sleep does
    json TimeSetForTest(int hour) {
        int d, h, m;
        ogame->GetTime(d, h, m);
        ogame->SetTime(d + 1, hour, 0);
        json r;
        r["from"] = { d, h, m };
        r["to"] = { d + 1, hour, 0 };
        return r;
    }
}
