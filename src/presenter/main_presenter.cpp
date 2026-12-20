#include "presenter/main_presenter.h"
#include "view/main_window.h"

namespace viametric
{
void MainPresenter::Present(float deltaSeconds, float fps)
{
    timing_.Record(deltaSeconds, fps);
    switch (view_.Draw(timing_, showTiming_))
    {
    case MainWindow::Action::Exit:
        exitRequested_ = true;
        break;
    case MainWindow::Action::ToggleFrameTiming:
        showTiming_ = !showTiming_;
        break;
    case MainWindow::Action::None:
        break;
    }
}
} // namespace viametric
