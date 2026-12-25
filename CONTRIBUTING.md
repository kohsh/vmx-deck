# Contributing

Bug reports and pull requests are welcome. For anything large, please open an
issue first, so the work isn't wasted.

## Working on a change

1. [Development](docs/topics/development.md) lists the prerequisites, presets
   and recipes.
2. Keep to the rules in [AGENTS.md](AGENTS.md). They apply to people as well:
   layering, file organisation, warnings, and docs in step with the code.
3. Add a test. A bug fix needs one that fails without it.
4. Run the gate before you push:

   ```sh
   python3 vmxdeck.py --run format
   python3 vmxdeck.py --run gate        # gate-full for threading or memory changes
   ```

5. One logical change per commit, with a
   [conventional](https://www.conventionalcommits.org/) subject such as
   `fix(server): ...`.

You don't need a deck: the simulator and the emulated boards run everything.

## Third-party code

Don't copy it in. Fetch it with CMake, pinned to a commit, or use a NuGet
package. If it ships, add it to [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md),
to the licence table in `tools/release/package.py` and to `LIBRARIES` in
`tools/release/components.py`. Its licence has to be a permissive one.

By contributing you agree that your work is under the [MIT licence](LICENSE).
