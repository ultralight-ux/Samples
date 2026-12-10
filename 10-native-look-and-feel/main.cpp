#include <AppCore/App.h>
#include <AppCore/Window.h>
#include <AppCore/Dialogs.h>
#include <AppCore/Menu.h>
#include <Ultralight/DOM.h>

#include <cstdio>
#include <cstdlib>

using namespace ultralight;

///
/// Welcome to Sample 10!
///
/// In this sample we'll build a window that looks and feels native while every visible
/// pixel of it is drawn with HTML and CSS.
///
/// Four pieces of the Window API do the work:
///
///  - WindowFlags::CustomChrome removes the system title bar but keeps every native frame
///    behavior: the shadow and rounded corners, the resize edges, snap gestures, and the
///    system window menu. Our page draws the title bar and declares its draggable area
///    with the `app-region` CSS property. The window keeps its default buttons (the
///    traffic lights on macOS, buttons the library draws elsewhere) over the title bar,
///    and the page lays out around them and dims itself when the window is inactive in
///    CSS alone (`env(titlebar-area-*)` and `:window-inactive`), so the chrome needs no
///    native code of its own.
///  - Window::SetBackdrop() renders a native backdrop material behind our content: the
///    same blurred, theme-aware surface the OS draws for its own windows. The material
///    shows wherever the page is transparent, and where no live material is available the
///    library falls back to a solid theme-derived fill, so this code is safe everywhere.
///  - Window::ShowMenu() opens the Appearance menu as the platform's own popup menu
///    (Windows and macOS; the library draws it elsewhere). Its items run commands, the
///    same commands a menu bar or a keyboard shortcut would run.
///  - ShowMessageBox() opens the platform's own modal message box.
///
/// The pages adapt to the OS light/dark theme through the `prefers-color-scheme` media
/// query, and the menu can pin a theme instead: we pin the material (BackdropOptions) and
/// the page (View::set_preferred_color_scheme) together so they always agree.
///
/// The chrome page runs no script of their own; dom::Triggers wires its buttons to the
/// native methods below.
///

///
/// The commands the Appearance menu runs. "colorScheme" takes the scheme name as its
/// value; "about" overrides the label of the built-in About command; "quit" is built in.
///
UL_DECLARE_COMMANDS({ "colorScheme", "Color Scheme" },
                    { "about", "About This Sample" });

class MyApp : public WindowListener {
  RefPtr<App> app_;
  RefPtr<Window> window_;
  RefPtr<Panel> panel_;
  dom::Triggers chrome_listeners_;
public:
  MyApp() {
    ///
    /// Create our main App instance.
    ///
    app_ = App::Create();
    if (!app_) {
      std::fprintf(stderr, "App::Create failed: no window system is available.\n");
      std::exit(EXIT_FAILURE);
    }

    ///
    /// Create the window with custom chrome. It stays a normal framed window underneath,
    /// so the OS keeps the shadow, resize edges, snap gestures, and window animations. It
    /// starts hidden until its page is ready (see ShowWhenReady() below).
    ///
    window_ = Window::Create(app_->main_monitor(), 900, 620, false,
        WindowFlags::CustomChrome | WindowFlags::Resizable | WindowFlags::Maximizable |
        WindowFlags::Hidden);
    window_->SetTitle("Ultralight Sample 10 - Native Look and Feel");
    window_->set_listener(this);

    ///
    /// Request the main-window material. We leave the window background color unset so
    /// the material shows untinted; the page supplies its own translucent surfaces.
    ///
    window_->SetBackdrop(BackdropMaterial::Window);

    ///
    /// The page sits directly on the material, so its View must be transparent. Start
    /// from default_view_config() to keep the window-derived defaults (fonts, scale) and
    /// change only what we need.
    ///
    ViewConfig config = window_->default_view_config();
    config.is_transparent = true;
    panel_ = window_->AddPanel({}, config);

    ///
    /// Bind the menu's commands to this window.
    ///
    window_->commands()->Bind("colorScheme", [this](const CommandContext& context) {
      SetScheme(context.value().string_value());
    });
    window_->commands()->Bind("about", [] {
      ShowMessageBox("About This Sample",
                     "A frameless window with HTML chrome over a native backdrop "
                     "material. Drag the title bar, double-click it, snap the window, "
                     "and switch themes from the Appearance menu.");
    });

    ///
    /// Wire the chrome page. The menu button measures itself so the menu opens right
    /// underneath it.
    ///
    chrome_listeners_.On("#menu-button", "click",
                         [this](dom::Element button) { OpenMenu(button); });
    chrome_listeners_.On("#dialog-button", "click", [] {
      ShowMessageBox("Native Look and Feel",
                     "This is the platform's own message box, opened with "
                     "ShowMessageBox(). Everything else you see is HTML.");
    });
    if (chrome_listeners_.AttachTo(panel_->view().get()))
      panel_->view()->LoadURL("file:///chrome.html");

    ///
    /// Show the window once the chrome page has loaded and settled, so the first frame on
    /// screen is the finished chrome over the material instead of an empty frame.
    ///
    window_->ShowWhenReady();
  }

  virtual ~MyApp() {
    chrome_listeners_.DetachFrom(panel_->view().get());
  }

  ///
  /// Open the Appearance menu under its button. The anchor is in window content
  /// coordinates, which is what getBoundingClientRect() measures, so no conversion is
  /// needed. The call returns at once; the menu opens from the app's run loop.
  ///
  void OpenMenu(dom::Element button) {
    dom::DOMRect r = button.getBoundingClientRect();
    Rect anchor = { float(r.left()), float(r.top()), float(r.right()), float(r.bottom()) };
    window_->ShowMenu({ Item("colorScheme", "light", "Light"),
                        Item("colorScheme", "dark", "Dark"),
                        Item("colorScheme", "auto", "Match System"),
                        Separator(),
                        Item("about"),
                        Item("quit") }, anchor);
  }

  ///
  /// Force a theme, or follow the OS again. The material and the page each have their own theme
  /// control; setting both from one place keeps the glass and the content in agreement.
  ///
  void SetScheme(const String& name) {
    ColorScheme scheme = name == "light" ? ColorScheme::Light
                       : name == "dark"  ? ColorScheme::Dark
                                         : ColorScheme::Auto;
    BackdropTheme theme = name == "light" ? BackdropTheme::Light
                        : name == "dark"  ? BackdropTheme::Dark
                                          : BackdropTheme::Auto;

    window_->SetBackdrop(BackdropMaterial::Window, { .theme = theme });
    panel_->view()->set_preferred_color_scheme(scheme);
  }

  ///
  /// Inherited from WindowListener, called when the Window is closed.
  ///
  virtual void OnClose(ultralight::Window* window) override {
    app_->Quit();
  }


  void Run() {
    app_->Run();
  }
};

int main() {
  MyApp app;
  app.Run();

  return 0;
}
