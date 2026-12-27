#pragma once
// `cz_runtime --prepare [--game=<package or folder>]`: the whole first-run setup without a
// window, for another launcher to run (docs/recomplauncher.md has the contract).
//
// WHY IT EXISTS. The first start already unpacks the package, builds the shaders and
// generates the menu files, but only behind our own launcher and in our own progress window.
// RecompLauncher runs a setup step itself: it passes the player's file, reads
// `progress <0..1> <text>` lines from stdout, and shows the last lines when the exit code is
// not 0. The three steps are the ones main.cpp runs at boot; only the reporting is new.
//
// It unpacks straight from the player's file: no copy in assets/package, which would be
// 825 MB nobody needs again.
//
// The launcher runs it again after every update, sometimes without --game (the player
// deleted the package). A step whose output is current is skipped, so that run is short.
namespace Prepare
{
int Run(int argc, char** argv); // the process's exit code: 0 done, 1 failed, 2 bad arguments
}
