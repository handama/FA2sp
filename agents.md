# FA2sp contributor guidelines

## Choose verification by impact

**Skip builds, unit tests and CI monitoring for read-only tasks and changes limited to documentation or nonfunctional housekeeping.** For example, when removing old notes and their images or JSON attachments from `doc/`, check the deletion list and search for broken references.

Follow the user's explicit instructions about running or skipping checks. Choose checks based on how the changed files are used. For mixed changes, combine the applicable rows once. A screenshot in a guide and a bitmap compiled into a dialog need different checks.

| What changed | What to verify |
| --- | --- |
| Documentation, agent instructions, comments, ignore rules or unused tool metadata | Review the diff and affected paths. Check links after moves or deletions and use `git check-ignore` for ignore rules. |
| Translations or language tables only | Check keys, placeholders, encoding and consistency across languages. Record new labels in `Supplementary/文档/FALanguage新增标签.xlsx`. |
| Runtime data, Lua scripts or configuration | Validate the format and exercise the affected behavior with a focused check. |
| Tooling, CI or packaging scripts | Check syntax and exercise the changed step in isolation where possible. Inspect affected archive contents for packaging changes. |
| Individual host tests or fixtures only | Rebuild the test project if compiled inputs changed. Run the affected suites and confirm the filter matched the intended tests. |
| FA2sp code, compiled resources, project settings, linked dependencies or shared test infrastructure | Build the Release x86 solution and run the full host unit test suite. |
| MapGenerator implementation only | Follow `MapGenerator/AGENTS.md`. Build the generator and run its relevant regressions. Skip the host build and host tests. |
| The interface between FA2sp and MapGenerator | Build both components. Run the full host suite, relevant generator regressions and a representative end-to-end CLI case. |

Review staged, unstaged and new files in scope before committing or finishing edits. Required builds must have zero errors and required tests must pass. Report failed or blocked checks. Reuse results when the relevant inputs and environment are unchanged. Committing or pushing alone does not require another build or test run.

## Workspace and Git

- Keep unrelated edits and parallel worktrees intact. Stage only files in scope. Update a submodule pointer only when the task calls for it and verify the exact commit.
- Keep `FA2pp/` clean and untouched. Never modify or commit inside it without explicit user instructions.
- Push only when the user explicitly requests it.

## Host build and tests

FA2sp is a Win32 (x86) extension for `Supplementary/FinalAlert2YR.dat`. Use Visual Studio 2022 with MSVC v143 and C++20. The host depends on `FA2pp`, `MFC42`, `googletest` (v1.15.2), `lexilla` and `scintilla`. It builds and runs its unit tests independently of the optional MapGenerator CLI.

Run the relevant commands from the repository root. The solution uses `x86` and the individual test project uses `Win32`.

```bat
msbuild FA2sp.sln /m /p:Configuration=Release /p:Platform=x86
Scripts\RunUnitTest.bat
```

For a focused test change, replace the example filter with the affected suite.

```bat
msbuild FA2sp.UnitTest\FA2sp.UnitTest.vcxproj /m /p:Configuration=Release /p:Platform=Win32
Scripts\RunUnitTest.bat --gtest_filter=SequencedKeyListTest.*
```

**Never load `FA2sp.dll` and `FA2sp.UnitTest.dll` together.** Both hook the host process. Use `Scripts\RunUnitTest.bat` to isolate the main DLL, launch the tests through Syringe and restore the DLL. Run tests sequentially when they share the same DLLs or temporary XML report.

The test DLL hooks `CFinalSunApp::InitInstance` at `0x41FAD0` and exits before the editor UI starts. Check the runner's exit code and GoogleTest summary. Syringe's exit code only reports injection status. The reports are `Supplementary/UnitTest.log` and `Supplementary/UnitTest.xml`. For injection failures, inspect `Supplementary/syringe.log`.

## Local packaging

For packaging work, use the relevant command below. The default builds YR, MO and RN archives in `dist/`.

```powershell
./Scripts/PackageRelease.ps1
./Scripts/PackageRelease.ps1 -Target RN -Version v1.6.4
```
