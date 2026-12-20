#include "presenter/main_presenter.h"
#include "view/main_window.h"

namespace viametric
{
void MainPresenter::Present()
{
    if (view_.Draw() == MainWindow::Action::Exit)
        exitRequested_ = true;
}
} // namespace viametric
