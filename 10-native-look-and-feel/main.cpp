#include <AppCore/App.h>
#include <AppCore/Window.h>
#include <AppCore/Dialogs.h>
#include <Ultralight/DOM.h>

#include <chrono>
#include <string>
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
///    so the chrome needs almost no native code.
///  - Window::SetBackdrop() renders a native backdrop material behind our content: the
///    same blurred, theme-aware surface the OS draws for its own windows. The material
///    shows wherever the page is transparent, and where no live material is available the
///    library falls back to a solid theme-derived fill, so this code is safe everywhere.
///  - Window::CreatePopup() gives us a real OS window for the appearance menu: it can
///    extend beyond our bounds, never steals focus, and auto-dismisses like a native menu.
///  - ShowMessageBox() opens the platform's own modal message box.
///
/// The pages adapt to the OS light/dark theme through the `prefers-color-scheme` media
/// query, and the menu can pin a theme instead: we pin the material (BackdropOptions) and
/// the page (View::set_preferred_color_scheme) together so they always agree.
///
/// The chrome pages run no script of their own; dom::Triggers wires their buttons to the
/// native methods below.
///

static constexpr double kMenuWidth = 240;
static constexpr double kMenuHeight = 182;

class MyApp : public WindowListener {
  RefPtr<App> app_;
  RefPtr<Window> window_;
  RefPtr<Panel> panel_;
  RefPtr<Window> menu_;
  RefPtr<Panel> menu_panel_;

  dom::Triggers chrome_listeners_;
  dom::Triggers menu_listeners_;

  ///
  /// Held page handles: the root elements receive window-state classes and the current
  /// theme choice, and CSS does the rest.
  ///
  dom::Element chrome_root_;
  dom::Element menu_root_;

  ///
  /// Toggle bookkeeping for the menu button: a press on the button while the menu is
  /// open auto-dismisses the menu before the button's click handler runs, so the two
  /// timestamps below let that click be recognized as the toggle's close half.
  ///
  std::chrono::steady_clock::time_point menu_dismissed_at_ {};
  std::chrono::steady_clock::time_point menu_button_pressed_at_ {};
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
    /// The appearance menu: a pooled popup, created hidden once and re-shown on demand.
    /// Popups default to Dismiss::Auto, so the library hides it exactly the way the OS
    /// dismisses a native menu (a press outside it, Esc, the owner moving).
    ///
    menu_ = Window::CreatePopup(window_, 0, 0, kMenuWidth, kMenuHeight, WindowFlags::Hidden);
    menu_->set_listener(this);
    menu_->SetBackdrop(BackdropMaterial::Popup);

    ViewConfig menu_config = menu_->default_view_config();
    menu_config.is_transparent = true;
    menu_panel_ = menu_->AddPanel({}, menu_config);

    ///
    /// Wire the chrome page. The menu button measures itself so the popup opens right
    /// underneath it.
    ///
    chrome_listeners_.On("#menu-button", "mousedown", [this] {
      menu_button_pressed_at_ = std::chrono::steady_clock::now();
    });
    chrome_listeners_.On("#menu-button", "click",
                         [this](dom::Element button) { OpenMenu(button); });
    chrome_listeners_.On("#dialog-button", "click", [] {
      ShowMessageBox("Native Look and Feel",
                     "This is the platform's own message box, opened with "
                     "ShowMessageBox(). Everything else you see is HTML.");
    });
    chrome_listeners_.OnDOMReady([this](dom::Document doc) {
      chrome_root_ = doc.documentElement();
      ApplyPlatformChrome();
    });
    if (chrome_listeners_.AttachTo(panel_->view().get()))
      panel_->view()->LoadURL("file:///chrome.html");

    ///
    /// Wire the menu page: three theme choices, the about box, and quit.
    ///
    menu_listeners_.On("[data-scheme]", "click", [this](dom::Element item) {
      SetScheme(std::string(item.dataset["scheme"]));
    });
    menu_listeners_.On("#about", "click", [this] {
      menu_->Hide();
      ShowMessageBox("About This Sample",
                     "A frameless window with HTML chrome over a native backdrop "
                     "material. Drag the title bar, double-click it, snap the window, "
                     "and switch themes from this menu.");
    });
    menu_listeners_.On("#quit", "click", [this] { app_->Quit(); });
    menu_listeners_.OnDOMReady([this](dom::Document doc) {
      menu_root_ = doc.documentElement();
      menu_root_.dataset["scheme"] = "auto";
    });
    if (menu_listeners_.AttachTo(menu_panel_->view().get()))
      menu_panel_->view()->LoadURL("file:///menu.html");

    ///
    /// Show the window once the chrome page has loaded and settled, so the first frame on
    /// screen is the finished chrome over the material instead of an empty frame.
    ///
    window_->ShowWhenReady();
  }

  virtual ~MyApp() {
    chrome_listeners_.DetachFrom(panel_->view().get());
    menu_listeners_.DetachFrom(menu_panel_->view().get());
  }

  ///
  /// Leave room for the window's default buttons. They overlay the title bar at one end
  /// (the start on macOS, the end on Windows and Linux), so we read their area and tell
  /// the page how much space to keep clear at each end. The side comes from the area
  /// itself, never from the platform. The area is empty until the buttons are first laid
  /// out, so we read it again when the window shows and whenever it resizes.
  ///
  void ApplyPlatformChrome() {
    if (!chrome_root_)
      return;
    Rect controls = window_->window_control_bounds();
    double width = window_->width();
    double start = 0, end = 0;
    if (!controls.IsEmpty()) {
      if (controls.left + controls.right < width)
        start = controls.right;
      else
        end = width - controls.left;
    }
    chrome_root_.style.setProperty("--controls-start", std::to_string((int)start) + "px");
    chrome_root_.style.setProperty("--controls-end", std::to_string((int)end) + "px");
  }

  ///
  /// Open the appearance menu right under its button. Popup coordinates are relative to
  /// the owner's content area, which is exactly what getBoundingClientRect() measures, so
  /// no conversion is needed.
  ///
  void OpenMenu(dom::Element button) {
    // If this same press already auto-dismissed the open menu, the click is the close
    // half of a toggle: swallow it instead of reopening.
    auto press_to_dismiss = menu_button_pressed_at_ - menu_dismissed_at_;
    if (press_to_dismiss > std::chrono::milliseconds(-150)
        && press_to_dismiss < std::chrono::milliseconds(150))
      return;

    dom::DOMRect rect = button.getBoundingClientRect();
    menu_->MoveTo(rect.x + rect.width - kMenuWidth, rect.bottom() + 6);
    menu_->Show();
  }

  ///
  /// Pin or unpin the theme. The material and the page each have their own theme
  /// control; setting both from one place keeps the glass and the content in agreement.
  ///
  void SetScheme(const std::string& name) {
    ColorScheme scheme = name == "light" ? ColorScheme::Light
                       : name == "dark"  ? ColorScheme::Dark
                                         : ColorScheme::Auto;
    BackdropTheme theme = name == "light" ? BackdropTheme::Light
                        : name == "dark"  ? BackdropTheme::Dark
                                          : BackdropTheme::Auto;

    window_->SetBackdrop(BackdropMaterial::Window, { .theme = theme });
    menu_->SetBackdrop(BackdropMaterial::Popup, { .theme = theme });
    panel_->view()->set_preferred_color_scheme(scheme);
    menu_panel_->view()->set_preferred_color_scheme(scheme);

    menu_root_.dataset["scheme"] = name.c_str();
    menu_->Hide();
  }

  ///
  /// Inherited from WindowListener, called when the library auto-dismisses the menu
  /// (a press outside it, Esc, the window moving). Recorded for the toggle above.
  ///
  virtual void OnDismiss(ultralight::Window* window) override {
    if (window == menu_.get())
      menu_dismissed_at_ = std::chrono::steady_clock::now();
  }

  virtual void OnActivationChanged(ultralight::Window* window, bool active) override {
    if (window == window_.get())
      chrome_root_.classList.toggle("is-inactive", !active);
  }

  virtual void OnShow(ultralight::Window* window) override {
    if (window == window_.get())
      ApplyPlatformChrome();
  }

  virtual void OnResize(ultralight::Window* window, double width, double height) override {
    if (window == window_.get())
      ApplyPlatformChrome();
  }

  ///
  /// Inherited from WindowListener, called when the Window is closed. The menu is owned
  /// by the main window and dies with it, so only the main window's close quits.
  ///
  virtual void OnClose(ultralight::Window* window) override {
    if (window == window_.get())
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
