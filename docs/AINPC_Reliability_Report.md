# AINPC reliability report

Both Win64 Development targets built with Unreal Engine 5.6. All nine automation tests passed. The two village runs used the project’s ThirdPerson map and NullRHI for 35 simulated seconds each.

## Changes

- Combat eligibility was checked before scoring a winner and again before hits. Friendly focus fallback was removed.
- Action cooldowns now start on exit. Distance throttling uses elapsed time.
- Dialogue used weak references and original recipients. Request generation prevented stale replies.
- Memory was capped, and only submitted items were removed on success.
- Damage and death fed reputation. Witnesses were counted once.
- Added Blueprint Capture and Restore functions on UAINPCSocialSaveGame for one NPC’s bonds. The game must explicitly store and reload that snapshot.
- IDs were made independent of random names.
- The game defaults to offline play. Set DEEPSEEK_API_KEY in the editor process for optional DeepSeek V4.1 Flash. Use -NoAINPCLLM for offline testing.
- Missing gameplay tags were restored, personality initialization was corrected, and editor-only calls were fixed in the Win64 development build.

## Verification

| Run | Result | Log under Saved/Logs |
| --- | --- | --- |
| Editor and game Development builds | Succeeded | UnrealBuildTool |
| AINPC automation | 9 passed, 0 failed | AINPCReleaseTests.log |
| Offline village | Exit 0, 12 action switches, no logged errors, 749 warning lines | AINPCReleaseVillage.log |
| Mock village | Exit 0, 11 switches, 2 requests to the local fixture, no logged errors, 744 warning lines | AINPCReleaseMock.log |

Tests covered the human NPC Blueprint changing from friendly to hostile and back, target selection and cooldown, distance scheduling, bounded memory, delayed consolidation, delayed social replies, intent validation, damage and death reactions, and a social save round trip in memory. The two village runs showed no invalid gameplay tag warnings or targetless attack warnings. The editor-only headless runner crashed in Slate before testing. The passing runs used the game context.

To repeat the tests with the editor closed, run the following in PowerShell after building the Development Editor target.

~~~powershell
& 'D:/Unreal/UE_5.6/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' 'D:/UnrealProject/AINPC/AINPC.uproject' -game /Engine/Maps/Entry '-ExecCmds=Automation RunTests AINPC.;Quit' '-TestExit=Automation Test Queue Empty' -NoAINPCLLM -NullRHI -unattended -nosound -stdout
~~~

## Remaining work

- Revoke any keys previously saved in Git. Tracked working files were cleaned. Git history was preserved. The desktop credential was used only to authenticate the requested external work. Its filename exposes the key to file listings.
- Inspect collision on SM_LargeHouse_Side and SM_LargeHouse_Walls in WindmillValley. Unreal reported empty collision hulls. The PedestrianAnims mannequin skeleton references a missing /Engine/EngineMeshes/Humanoid package. No binary assets were edited.
- Test live gameplay responses, packaging, visual behavior, sustained simulation and frame costs. Only social bonds have the new snapshot API. Runtime-spawned NPCs outside stable village slots need their saved identity restored by the spawning system.
- DeepSeek handled 27 bounded requests across implementation, review and reporting. 22 used V4.1 Flash and 5 used V4 Pro before the model preference was specified. The external workers received selected source excerpts or task summaries. No worker had direct filesystem access.
