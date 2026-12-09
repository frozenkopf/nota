// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 Egor Khindikaynen (Nota). See LICENSES/ for license terms.

// Piège X11 pour les tests hébergeant des éditeurs natifs : sur Linux, les erreurs X11
// asynchrones (ex. BadWindow au détachement des fenêtres d'édition) tuent le processus via
// le gestionnaire d'erreurs Xlib par défaut. On les compte et on les signale en fin de run :
// le GUI est du best-effort dans les tests.
//
// À inclure en DERNIER dans le .cpp hôte : X11/X.h définit None et Always comme des macros
// qui confondent les en-têtes Catch2 (ShowDurations::Always, ColourMode::None).
#pragma once

#if defined(NOTA_TEST_HAS_X11)

#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include <X11/Xlib.h>

#include <cstdio>

namespace nota::plugin_test {

inline int gTrappedX11Errors = 0;
inline int countX11Errors(Display*, XErrorEvent*) {
    ++gTrappedX11Errors;
    return 0;
}
// Installé au chargement du binaire et jamais restauré : couvre aussi le teardown JUCE en
// fin de processus, là où le BadWindow frappe le plus souvent.
[[maybe_unused]] inline const XErrorHandler gX11TrapInstalled = XSetErrorHandler(&countX11Errors);

// Rapporte en toute fin de run les erreurs X11 piégées — y compris celles du teardown JUCE
// en fin de processus, qui échappent aux TEST_CASE eux-mêmes.
class X11TrappedErrorsListener final : public Catch::EventListenerBase {
  public:
    using Catch::EventListenerBase::EventListenerBase;
    void testRunEnded(Catch::TestRunStats const&) override {
        if (gTrappedX11Errors > 0) {
            std::fprintf(stderr,
                "WARNING: X11: %d async error(s) trapped during the whole run (editor lifecycle "
                "and/or JUCE teardown, e.g. BadWindow) — window-manager quirk, not a Nota failure; "
                "tests kept running\n",
                gTrappedX11Errors);
        }
    }
};
CATCH_REGISTER_LISTENER(X11TrappedErrorsListener)

} // namespace nota::plugin_test

#endif // NOTA_TEST_HAS_X11
