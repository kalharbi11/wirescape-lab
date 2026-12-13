<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Owner directive — Revised development priorities and continuous execution
**November 29, 2026**

## 1. Overall direction

I am satisfied with the general direction of the roadmap and the recent development progress. I do not want to substantially change the longer-term vision or bring forward every parked architectural milestone.

However, I want to revise our immediate priorities, remove unnecessary dependencies, and ensure that development continues without repeatedly waiting for my input, availability or hardware testing.

Our objectives remain:

- A stable, efficient and enjoyable Studio environment for designing and playing patches.
- A reliable headless Player running on the Raspberry Pi.
- One shared engine and module architecture.
- A fast, practical module development workflow.
- The ability to expand the platform toward other hardware, compilation targets and more sophisticated interfaces in the future.

We are now at a stage where expanding and using the system should increasingly inform architectural development, rather than completing architecture in isolation before using it.

## 2. Continuous module promotions — standing authorization

I approve the promotion of all remaining 19 modules and module upgrades currently developed in wirescape-test.

Do not wait for individual owner authorization to start each promotion.

Module promotion should become a continuous workstream. As long as eligible modules remain in the workshop, the next promotion should be prepared or in progress.

I suggest beginning with:

1. Random.
2. Clock Div/Mult.
3. Rhythm Lanes.

After that, the Architect can determine the order of the remaining promotions according to readiness, dependencies, risk and what provides useful information about the architecture.

The existing order for the envelopes, LFO and modulation batches is reasonable, but it is not a mandatory sequence. If a module encounters a blocker, move to another eligible module while the blocker is resolved.

Preserve serial integration where shared generated files or other genuine conflicts require it. However, preparation, workshop verification and necessary corrections for future promotions may happen ahead of time where safe.

My authorization is to develop, verify and promote these modules under the applicable technical requirements. It is not an instruction to merge known defects or bypass correctness checks.

I will review their musical behaviour, appearance and usability as they become available. My review should generally be a follow-up activity, not a prerequisite for starting or merging technically correct implementations.

## 3. M6 — Continuous improvement of module development and promotion

I want the objectives of M6 to continue alongside module promotions.

I understand that the previous lab-specific M6 implementation has been retired because wirescape-test now serves much of that purpose. I do not want to duplicate existing tooling or automatically restore obsolete tasks.

Instead, I want M6 to become an ongoing improvement process spanning both repositories.

Every module promotion should provide informative evidence about:

- The ease of developing modules independently.
- SDK capabilities and limitations.
- Module registration and discovery.
- Testing requirements in both repositories.
- Compatibility between workshop pins and current lab development.
- The promotion procedure itself.
- Manual intervention and unnecessary complexity.
- Useful versus redundant CI checks.
- Architectural assumptions that are proving correct or incorrect.

Each promotion should include a short findings section documenting meaningful problems or opportunities for improvement.

If something repeatedly requires manual correction, consider whether the tooling or architecture should be changed rather than continuing to repeat the same workaround.

### Reconsidering existing protocols and gates

Some of our current protocols and workflows were introduced to address anticipated risks before we had substantial practical module promotion experience.

We now have an opportunity to review those assumptions against actual evidence.

If a feared problem is not occurring, a process is duplicating existing evidence, or a restriction is disproportionately expensive relative to its benefit, the Architect should reconsider whether that process remains necessary.

Conversely, if promotions expose risks that were not sufficiently anticipated, improve the relevant testing, protocols, architecture or workflow.

I authorize evidence-based revisions to:

- Module promotion procedures.
- Testing tiers and the division of testing between repositories.
- CI scheduling and test selection.
- Module validation and registration procedures.
- Pin maintenance and synchronization.
- Review and approval requirements.
- Promotion tooling and automation.
- The wider development workflow where it directly affects module development.

Do not interpret this as permission to conceal failures or weaken essential product guarantees.

Real-time safety, compatibility with existing saved patches, correct DSP behaviour, deterministic evidence and protection against unintended regressions remain important.

Where a requirement is changed, explain what risk it originally addressed, what practical experience has shown, and what the replacement procedure guarantees.

The goal is a simpler and more effective development process, not merely a process with fewer checks.

## 4. M8 — Continue SDK and module architecture development

I want M8-related work to continue.

The SDK and module architecture should evolve alongside actual module development and promotion.

Do not necessarily reopen the entirety of M8 as one large sequential migration. Prioritize work that addresses demonstrated limitations and meaningfully improves module development.

Current examples include:

- Module-to-UI telemetry and live readouts.
- Temporary prepare-time allocation and release of scratch memory.
- Shared SDK functionality that eliminates duplicated implementations.
- Cleaner module-owned configuration and presentation.
- Host capabilities and services required by real modules.
- Improved portability and independence from engine-specific code.
- Reducing unnecessary module-specific code in the engine and Studio.

Review the existing M8 contract against what has already been achieved through MB2, MB3, SDK-1, PRES and subsequent work.

Where the original M8 plan is outdated, revise it rather than completing redundant architectural steps for the sake of satisfying an old roadmap.

I want SDK improvements to make modules easier to write, test, integrate and eventually compile for different environments.

Use the existing workshop and upcoming promotions as practical witnesses for SDK improvements.

If a limitation affects one module, assess whether it is an isolated need or a useful general capability. Avoid unnecessary abstractions, but do not force modules into awkward workarounds where a well-defined shared capability is warranted.

## 5. Studio functionality — high priority

Continue completing and refining the near-term Studio functionality.

My priorities are:

### Macro and mapping

- Complete remaining real-engine Macro verification.
- Complete the MM acceptance evidence.
- Measure the performance and practical cost of mapping nodes and Macro pages.
- Verify that the mapping workflow is consistent across MIDI, OSC and internal controls.
- Incorporate findings from my usage when available.

Hosted measurements and device-free verification should continue without waiting for Pi measurements.

### Lock structure mode

Continue the design and implementation planning for a mode that lets a user interact with a patch without accidentally changing its structure.

The Architect and reviewer can prepare a concrete proposal covering what is locked, what remains editable and how users enter and exit the mode.

Where an important usability decision requires me, present the alternatives clearly and continue unrelated work in the meantime.

### Player preview

Continue the design and planning for a Studio experience that lets me preview or interact with a patch as it would be used in the Player.

The goal is to make the transition from designing patches to playing them more natural.

Reuse the existing engine, Player contract and Studio functionality wherever possible. Avoid building a separate competing implementation of the Player.

## 6. Panel flexibility — high priority, separate from full M12

I want the practical panel flexibility improvements to continue now.

In particular:

- Module-shipped presets.
- Individual module accent colours.
- Live module telemetry.
- Readouts and useful module-specific feedback.
- Improvements that reduce the need for hard-coded module-specific Studio logic.

For presets, my proposed starting direction is a module-owned presets file, with the presets exposed through the existing module-card dropdown. This should be extensible to a more sophisticated preset browser later without requiring us to design that browser now.

For colours, use optional theme-aware accent tokens as the initial approach. They should preserve a coherent appearance across Studio themes.

Provide representative screenshots of complete patches rather than only isolated module cards.

For telemetry and readouts, prioritize a properly defined, reusable SDK and engine capability. Do not introduce a GUTTR-specific telemetry path when the same capability would benefit other instruments and modules.

These incremental improvements should continue independently of the larger custom-panel design.

### Full M12 remains deferred

I want more time to think about the longer-term panel and UI architecture.

Do not treat this authorization for presets, accents, telemetry and readouts as authorization to complete the full M12 custom HTML panel system, sandbox, custom editor migration or advanced developer-mode experience.

The existing long-term M12 direction can remain documented. I will revisit it when I have had more time to develop my ideas.

Small device-free experiments or useful measurements may be prepared where they directly support the current work, but I do not want the full custom-panel architecture to become a major active implementation track yet.

## 7. Scripting — high priority

I want the remaining Studio and desktop scripting functionality to continue.

This includes:

- SC3: Desktop script runner and helper integration.
- SC6: Automatic synchronization of linked script configuration.
- SC7: Script controls and interaction.
- Preparation of the design for SC5 script panels and tool-host functionality.

The headless H-10 runner and helper library have already merged in wirescape-headless PR #17. Verify the exact merged source and update the lab dependency state so this work is not unnecessarily held.

Use the shared runner rather than developing incompatible Studio and Player implementations.

Maintain the existing security and patch-independence guarantees. Patches should remain playable without depending on the availability of a script.

Where script panels intersect with the larger M12 sandbox or tool-host design, separate the independently implementable scripting functionality from the custom-interface architecture.

I want useful scripting capabilities to become available without waiting for every future UI capability to be designed.

## 8. Stability, performance and hardware validation

Stability remains a major priority.

I want the following work to continue:

- Remaining Echo knob regression coverage.
- OSC stability and soak validation.
- Investigation of Windows timing failures.
- Real hardware performance evidence.
- Verification of gapless editing.
- Verification of transport and Groove behaviour.
- Investigation of any stuck notes, dropped events, audible interruptions or crashes.
- Player reliability and interoperability.

The four recently merged OB-c regression tests are good progress. Finish the remaining Echo case, including whatever trace fixture is required to represent actual Studio parameter gestures.

For OSC, distinguish between demonstrated defects, permitted and documented transition behaviour, and hardware-related timing limitations. Do not report absolute stability based solely on successful device-free CI.

Where practical, every reproducible owner-reported problem should result in an automated regression test.

Continue the remaining Windows setup and dependency compatibility work, but do not let the unavailability of a local Codex worker block unrelated work.

## 9. M4, M7 and OB1 acceptance

I want the Architect to reconcile the current state of M4 and M7 against the actual merged implementation and evidence.

Both milestones appear to be substantially implemented.

For M4:

- Reconcile the edit-continuity measurements.
- Confirm which numerical acceptance criteria have been met.
- Identify any remaining technical exceptions.
- Give me a clear list of the real-world listening and interaction tests I need to perform.

For M7:

- Reconcile the DSP improvement results.
- Confirm the required integrated after-measurements are complete.
- Prepare a consolidated listening package containing the relevant before/after audio pairs.
- Include the 15 distinct affected bundled patches and the separate event-specific examples.
- Clearly explain what I should listen for in each case.

Please formally accept the numerical portions of these milestones wherever the existing contracts permit it.

Do not wait for my listening or hardware results before accepting independently verified technical work.

My missing evidence should be clearly recorded as pending owner validation, never claimed to have passed.

Apply the same principle to OB1. Preserve its release criteria and outstanding owner requirements, but do not let them block subsequent development.

## 10. I am available for hardware testing

I am open to performing hardware tests today.

Please prepare one consolidated and prioritized owner-testing plan rather than sending me many disconnected requests.

For each test, give me:

- The exact repository and candidate SHA.
- Whether I need Windows, the Pi, an audio interface, a MIDI controller or another physical device.
- Whether a local agent can perform the test independently.
- The precise commands or Studio interaction steps.
- What result constitutes success.
- What I should record if something goes wrong.
- Which milestone or acceptance requirement the test satisfies.

Prioritize tests that close outstanding acceptance requirements or provide the greatest useful information.

The plan should include M4 listening, M7 listening, OB1 continuity, real saved-patch compatibility, Macro performance, GUTTR performance, Groove behaviour and the relevant Player tests.

Separate short interactive tests from longer unattended measurements and soaks.

If several tests can use the same candidate build, hardware configuration or recording session, consolidate them.

Avoid requiring repeated setup of nearly identical builds unless there is a clear technical reason.

For tests that can run without audio devices or physical interaction, prepare instructions that a local agent can execute.

If I cannot perform a particular test immediately, record it and continue development.

## 11. Owner decisions should not unnecessarily stop development

One of my main concerns is that development repeatedly reaches a state where the queue appears exhausted even though substantial planned work remains.

I want to reduce unnecessary owner-dependent release conditions.

Use the following distinction.

### Technical decisions

The Architect and Planner should normally decide:

- DSP correctness.
- SDK architecture within agreed goals.
- Testing and CI implementation.
- Module promotion order.
- Dependency and task scheduling.
- Performance investigation.
- Refactoring and maintenance.
- Technical protocol and workflow improvements.

Do not require my approval for routine technical decisions.

### Owner reviews

For implementations where the design is already agreed, agents should proceed with development and verification.

My subsequent review of the sound, appearance or usability becomes a follow-up improvement task if needed.

### Genuine owner decisions

Ask me when there is an important creative choice, a significant product-direction decision, or a user-facing behaviour that cannot reasonably be inferred from the existing design.

Present a concise recommendation and alternatives.

While awaiting my decision, continue all unrelated work.

### Hardware evidence

Hardware validation remains important, but my availability should not determine the overall development throughput.

Record pending tests separately.

When I submit evidence, review it and incorporate any necessary fixes into the appropriate queue.

A reported crash, data loss, stuck note or significant audible defect should receive prompt priority in the relevant workstream.

## 12. Scheduling and continuous execution

Keep the automatic workflow and its path-conflict protections.

I suggest maintaining concurrent work across the following areas:

1. Continuous module promotions.
2. Workshop improvements, M6 and M8.
3. Studio functionality and practical panel flexibility.
4. Stability, performance and regression coverage.
5. Scripting, installation and supporting infrastructure.

These are workstreams, not fixed agent assignments or mandatory permanent lanes.

If a workstream has no eligible task, its capacity should be used elsewhere.

Maintain enough prepared tasks to avoid unnecessary queue starvation. Where a task has an unresolved dependency, identify independent work that can proceed.

In particular, the module promotion stream should not repeatedly stop after each module waiting for my authorization.

Prepare subsequent promotions, workshop corrections and supporting work ahead of time where safe.

Continue to improve the automated development workflow based on actual trial findings. Resolve dispatch stalls, unnecessary correction rounds, avoidable token consumption, redundant CI activity and other demonstrated inefficiencies.

The workflow should support product development, rather than becoming the sole focus of development whenever it encounters a problem.

## 13. Longer-term roadmap

Keep the larger long-term vision substantially where it is.

I am not requesting a wholesale reopening of:

- M5 protocol evolution.
- M9 live module replacement and hot-reloading.
- M10 production compilation, Daisy and CLAP integration.
- The remaining larger M11 host-service and capability expansion.
- Full M12 custom panels and developer mode.

Preserve the existing designs and dependencies where they remain appropriate.

The bounded experiments already proposed for wirescape-test can remain in the plan. They should not displace the immediate priorities described above.

If practical module development exposes a compelling reason to bring forward a specific capability, document the evidence and assess that individual capability rather than automatically reopening an entire milestone.

## 14. Requested outcome from the Architect

Please translate this direction into an updated, executable development plan across wirescape-lab and wirescape-test.

Specifically:

- Reconcile the roadmap against actual merged work.
- Release the remaining module promotions under standing owner authorization.
- Establish continuous promotion and workflow improvement.
- Reframe M6 as an ongoing cross-repository improvement workstream.
- Continue evidence-driven M8 development.
- Release independent Studio, panel flexibility, scripting and stability tasks.
- Remove outdated dependencies and unnecessary owner-release conditions.
- Prepare the consolidated hardware-testing package.
- Update M4, M7 and OB1 acceptance status.
- Keep the future milestones documented without unnecessarily activating their full scope.
- Ensure the automatic workflow has enough eligible work to continue when individual tasks are blocked.

The overall objective is continuous, evidence-driven progress, with a development process that becomes more effective as we gain experience using it.

My input and testing should improve the direction and quality of the project, not unnecessarily determine whether unrelated development can proceed.

Signed: Owner, 2026-11-29.
