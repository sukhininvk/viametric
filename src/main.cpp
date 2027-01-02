#include "application.h"
#include "localization.h"
#include "view/theme.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdlib>
#include <string>
#include <string_view>

int main(int argc, char** argv)
{
    // Exercise the installed loader and resource paths without opening a window.
    if (argc == 2 && std::string_view(argv[1]) == "--check-install")
    {
        const char* base = SDL_GetBasePath();
        if (!base)
            return EXIT_FAILURE;
        const auto resources = std::string(base) + "resources/";
        viametric::Localization strings;
        strings.Load(resources + "locales");
        ImGui::CreateContext();
        const bool hasFont = viametric::ui::LoadInterfaceFont(*ImGui::GetIO().Fonts);
        ImGui::DestroyContext();
        return hasFont && std::string_view(strings.Get("app.title")) != "app.title"
            ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    viametric::Application app;
    return app.Run();
}
