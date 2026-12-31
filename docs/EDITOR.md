# Persistent build runner

The editor stays open while the agent edits a C source file. It watches that
file, calls `scripts/build_game.bat`, displays compiler output, and starts the
new game after a successful compile. The game runs in its own window.

## Start

Build v5.6 once, then start the runner with a source file:

```bat
scripts\build.bat
scripts\editor.bat examples\quickstart.c
```

Or launch `build/bin/r3d/se_editor.exe --source C:\path\to\game.c`. The
editor starts a build immediately. `--no-watch` disables automatic builds;
the Build + Run button still works.

## Replace behavior

While a build is running, the current game remains open. Each build writes to a
unique executable path because Windows locks an executable while it runs. If
compilation succeeds, the runner stops the old game and launches the new one.
If compilation fails, the current game stays open and the compiler output
remains visible in the runner.

The runner checks the source file for changes and waits briefly for writes to
settle before building. This keeps partially written files from triggering a
build. The human can also press **BUILD + RUN**, **STOP**, or toggle **WATCH**.

## Agent workflow and limits

The agent edits the selected `.c` file. The runner watches only that file;
changes to included headers do not trigger a build yet. The runner uses the
project's existing compiler script and launches the game as a separate process
and window. It does not embed game rendering or automatically inspect the game
process. Game code can call the `SEAgent...` API, including
`SEAgentCaptureScreenshot`, from inside its own process. A transport for
returning those observations to an agent is a later addition.

The runner replaces the old process after a successful build. It terminates
the old game process when replacing it or when the runner closes.
