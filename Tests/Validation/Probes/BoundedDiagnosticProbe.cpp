#include "RuntimeDiagnostic.h"
#include <cstdio>
int main() {
    JetEngine::Core::DiagnosticRecorder recorder;
    char phase[] = "Tick";
    recorder.Record("Session.Open");
    for (unsigned i = 0; i < 5000; ++i)
        recorder.Record("Frame", JetEngine::Core::DiagnosticOutcome::Success, 1, 1, "payload",
                        phase);
    phase[0] = 'X';
    if (recorder.Events().size() != 4097 || recorder.Retention().ordinaryDropped != 904)
        return 1;
    if (recorder.Events()[1].phaseName != "Tick")
        return 2;
    for (unsigned i = 0; i < 1100; ++i)
        recorder.Record("Session.Close");
    if (recorder.Events().size() != 5120 || recorder.Retention().criticalDropped != 77 ||
        !recorder.Retention().Inconclusive())
        return 3;
    std::puts(
        "Bounded diagnostic Android probe: passed (5120 retained; 904 ordinary evicted; 77 critical dropped)");
}
