#include "mgfx_dialogs.h"

#include <dlfcn.h>
#include <cstring>

// GTK3 types and function pointers for dynamic loading
// This allows drag & drop to work when GTK is available without requiring it at build time
namespace {

// GTK types
using GtkWidget = void;
using GtkWindow = void;
using GtkTargetEntry = struct { const char* target; unsigned int flags; unsigned int info; };
using GdkDragContext = void;
using GdkEvent = void;
using GdkEventButton = void;
using GdkPixbuf = void;
using GList = void;

// GTK function pointer types
using gtk_init_check_t = int (*)(int*, char***);
using gtk_events_pending_t = int (*)();
using gtk_main_iteration_t = void (*)();
using gtk_invisible_new_t = GtkWidget* (*)();
using gtk_widget_destroy_t = void (*)(GtkWidget*);
using gtk_drag_begin_with_coordinates_t = GdkDragContext* (*)(GtkWidget*, void*, int, GdkEvent*, int, int);
using gtk_target_list_new_t = void* (*)(const GtkTargetEntry*, unsigned int);
using gtk_target_list_unref_t = void (*)(void*);
using gdk_drag_context_set_icon_pixbuf_t = void (*)(GdkDragContext*, GdkPixbuf*, int, int);
using g_signal_connect_data_t = unsigned long (*)(void*, const char*, void*, void*, void*, int);

// GIO function pointer types for file drag
using g_file_new_for_path_t = void* (*)(const char*);
using g_file_get_uri_t = char* (*)(void*);
using g_object_unref_t = void (*)(void*);
using g_free_t = void (*)(void*);

// GDK function types
using gdk_event_new_t = GdkEvent* (*)(int);
using gdk_event_free_t = void (*)(GdkEvent*);

// GTK Selection Data for drag-data-get signal
using gtk_selection_data_set_uris_t = void (*)(void*, char**);

// Loaded GTK function pointers
struct GTKFunctions {
    void* libgtk = nullptr;
    void* libgdk = nullptr;
    void* libgio = nullptr;
    void* libglib = nullptr;
    void* libgobject = nullptr;

    gtk_init_check_t gtk_init_check = nullptr;
    gtk_events_pending_t gtk_events_pending = nullptr;
    gtk_main_iteration_t gtk_main_iteration = nullptr;
    gtk_invisible_new_t gtk_invisible_new = nullptr;
    gtk_widget_destroy_t gtk_widget_destroy = nullptr;
    gtk_drag_begin_with_coordinates_t gtk_drag_begin_with_coordinates = nullptr;
    gtk_target_list_new_t gtk_target_list_new = nullptr;
    gtk_target_list_unref_t gtk_target_list_unref = nullptr;
    g_signal_connect_data_t g_signal_connect_data = nullptr;
    g_file_new_for_path_t g_file_new_for_path = nullptr;
    g_file_get_uri_t g_file_get_uri = nullptr;
    g_object_unref_t g_object_unref = nullptr;
    g_free_t g_free = nullptr;
    gdk_event_new_t gdk_event_new = nullptr;
    gdk_event_free_t gdk_event_free = nullptr;
    gtk_selection_data_set_uris_t gtk_selection_data_set_uris = nullptr;

    bool loaded = false;

    bool load() {
        if (loaded) return true;

        // Try GTK3 first
        libgtk = dlopen("libgtk-3.so.0", RTLD_LAZY);
        libgdk = dlopen("libgdk-3.so.0", RTLD_LAZY);
        libgio = dlopen("libgio-2.0.so.0", RTLD_LAZY);
        libglib = dlopen("libglib-2.0.so.0", RTLD_LAZY);
        libgobject = dlopen("libgobject-2.0.so.0", RTLD_LAZY);

        if (!libgtk || !libgdk || !libgio || !libglib || !libgobject) {
            unload();
            return false;
        }

        // Load GTK functions
        gtk_init_check = (gtk_init_check_t)dlsym(libgtk, "gtk_init_check");
        gtk_events_pending = (gtk_events_pending_t)dlsym(libgtk, "gtk_events_pending");
        gtk_main_iteration = (gtk_main_iteration_t)dlsym(libgtk, "gtk_main_iteration");
        gtk_invisible_new = (gtk_invisible_new_t)dlsym(libgtk, "gtk_invisible_new");
        gtk_widget_destroy = (gtk_widget_destroy_t)dlsym(libgtk, "gtk_widget_destroy");
        gtk_drag_begin_with_coordinates = (gtk_drag_begin_with_coordinates_t)dlsym(libgtk, "gtk_drag_begin_with_coordinates");
        gtk_target_list_new = (gtk_target_list_new_t)dlsym(libgtk, "gtk_target_list_new");
        gtk_target_list_unref = (gtk_target_list_unref_t)dlsym(libgtk, "gtk_target_list_unref");
        gtk_selection_data_set_uris = (gtk_selection_data_set_uris_t)dlsym(libgtk, "gtk_selection_data_set_uris");

        // Load GObject functions
        g_signal_connect_data = (g_signal_connect_data_t)dlsym(libgobject, "g_signal_connect_data");
        g_object_unref = (g_object_unref_t)dlsym(libgobject, "g_object_unref");

        // Load GIO functions
        g_file_new_for_path = (g_file_new_for_path_t)dlsym(libgio, "g_file_new_for_path");
        g_file_get_uri = (g_file_get_uri_t)dlsym(libgio, "g_file_get_uri");

        // Load GLib functions
        g_free = (g_free_t)dlsym(libglib, "g_free");

        // Load GDK functions
        gdk_event_new = (gdk_event_new_t)dlsym(libgdk, "gdk_event_new");
        gdk_event_free = (gdk_event_free_t)dlsym(libgdk, "gdk_event_free");

        // Check required functions
        if (!gtk_init_check || !gtk_invisible_new || !gtk_widget_destroy ||
            !gtk_drag_begin_with_coordinates || !gtk_target_list_new ||
            !g_signal_connect_data || !g_file_new_for_path || !g_file_get_uri ||
            !g_object_unref || !g_free) {
            unload();
            return false;
        }

        // Initialize GTK
        if (!gtk_init_check(nullptr, nullptr)) {
            unload();
            return false;
        }

        loaded = true;
        return true;
    }

    void unload() {
        if (libgtk) dlclose(libgtk);
        if (libgdk) dlclose(libgdk);
        if (libgio) dlclose(libgio);
        if (libglib) dlclose(libglib);
        if (libgobject) dlclose(libgobject);
        libgtk = libgdk = libgio = libglib = libgobject = nullptr;
        loaded = false;
    }
};

GTKFunctions& getGTK() {
    static GTKFunctions gtk;
    return gtk;
}

// Data passed to drag-data-get callback
struct DragData {
    std::string uri;
};

// Callback for drag-data-get signal
extern "C" void drag_data_get_callback(
    GtkWidget* widget,
    GdkDragContext* context,
    void* selection_data,
    unsigned int info,
    unsigned int time,
    void* user_data)
{
    (void)widget;
    (void)context;
    (void)info;
    (void)time;

    DragData* data = static_cast<DragData*>(user_data);
    if (data && getGTK().gtk_selection_data_set_uris) {
        char* uris[] = { const_cast<char*>(data->uri.c_str()), nullptr };
        getGTK().gtk_selection_data_set_uris(selection_data, uris);
    }
}

// Callback for drag-end signal
extern "C" void drag_end_callback(
    GtkWidget* widget,
    GdkDragContext* context,
    void* user_data)
{
    (void)context;
    (void)user_data;

    if (getGTK().gtk_widget_destroy) {
        getGTK().gtk_widget_destroy(widget);
    }
}

} // anonymous namespace

namespace mgfx::dialogs {

//------------------------------------------------------------------------------
// Clipboard Operations
//------------------------------------------------------------------------------

std::optional<std::string> getClipboardText() {
    // TODO: Implement using GTK or X11 clipboard
    return std::nullopt;
}

bool setClipboardText(std::string_view text) {
    (void)text;
    // TODO: Implement using GTK or X11 clipboard
    return false;
}

bool setClipboardFilePath(const std::filesystem::path& path) {
    (void)path;
    // TODO: Implement using GTK or X11 clipboard
    return false;
}

//------------------------------------------------------------------------------
// URL Operations
//------------------------------------------------------------------------------

bool openURL(std::string_view url) {
    // Try xdg-open as a simple fallback
    std::string command = "xdg-open '";
    command += url;
    command += "' &";
    return system(command.c_str()) == 0;
}

//------------------------------------------------------------------------------
// DialogContext Implementation
//------------------------------------------------------------------------------

struct DialogContext::Impl {
    void* window = nullptr;
    explicit Impl(void* w) : window(w) {}
};

DialogContext::DialogContext(void* nativeWindow)
    : impl_(std::make_unique<Impl>(nativeWindow)) {}

DialogContext::~DialogContext() = default;

DialogContext::DialogContext(DialogContext&&) noexcept = default;
DialogContext& DialogContext::operator=(DialogContext&&) noexcept = default;

//------------------------------------------------------------------------------
// Message Box
//------------------------------------------------------------------------------

MessageBoxResult DialogContext::showMessageBox(
    std::string_view message,
    std::string_view title,
    MessageBoxType type,
    MessageBoxCallback callback)
{
    (void)message;
    (void)title;
    (void)type;
    // TODO: Implement using GTK dialog or zenity/kdialog
    if (callback) {
        callback(MessageBoxResult::Cancel);
    }
    return MessageBoxResult::Cancel;
}

//------------------------------------------------------------------------------
// File Dialogs
//------------------------------------------------------------------------------

std::optional<std::filesystem::path> DialogContext::promptForFile(
    FileDialogMode mode,
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback)
{
    (void)mode;
    (void)extensions;
    (void)defaultPath;
    // TODO: Implement using GTK file chooser or zenity/kdialog
    if (callback) {
        callback({});
    }
    return std::nullopt;
}

std::vector<std::filesystem::path> DialogContext::promptForFiles(
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    MultiFileDialogCallback callback)
{
    (void)extensions;
    (void)defaultPath;
    // TODO: Implement using GTK file chooser or zenity/kdialog
    if (callback) {
        callback({});
    }
    return {};
}

std::optional<std::filesystem::path> DialogContext::promptForDirectory(
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback)
{
    (void)defaultPath;
    // TODO: Implement using GTK file chooser or zenity/kdialog
    if (callback) {
        callback({});
    }
    return std::nullopt;
}

//------------------------------------------------------------------------------
// Color Picker
//------------------------------------------------------------------------------

bool DialogContext::showColorPicker(
    Color& color,
    std::string_view title,
    ColorPickerCallback callback)
{
    (void)color;
    (void)title;
    (void)callback;
    // TODO: Implement using GTK color chooser or zenity/kdialog
    return false;
}

void DialogContext::closeColorPicker() {
    // Nothing to close
}

//------------------------------------------------------------------------------
// Drag & Drop (GTK3 via dynamic loading)
//------------------------------------------------------------------------------

bool DialogContext::beginFileDrag(
    const std::filesystem::path& path,
    const Rect& iconBounds)
{
    (void)iconBounds;  // GTK handles the drag icon automatically

    // Load GTK if not already loaded
    auto& gtk = getGTK();
    if (!gtk.load()) {
        return false;  // GTK not available
    }

    // Convert path to file URI
    void* gfile = gtk.g_file_new_for_path(path.c_str());
    if (!gfile) {
        return false;
    }

    char* uri = gtk.g_file_get_uri(gfile);
    gtk.g_object_unref(gfile);

    if (!uri) {
        return false;
    }

    std::string fileUri(uri);
    gtk.g_free(uri);

    // Create an invisible widget to initiate the drag
    GtkWidget* widget = gtk.gtk_invisible_new();
    if (!widget) {
        return false;
    }

    // Create drag data to pass to callback
    static DragData dragData;
    dragData.uri = fileUri;

    // Connect drag-data-get signal
    gtk.g_signal_connect_data(
        widget,
        "drag-data-get",
        reinterpret_cast<void*>(drag_data_get_callback),
        &dragData,
        nullptr,
        0  // G_CONNECT_DEFAULT
    );

    // Connect drag-end signal to clean up
    gtk.g_signal_connect_data(
        widget,
        "drag-end",
        reinterpret_cast<void*>(drag_end_callback),
        nullptr,
        nullptr,
        0
    );

    // Create target list for text/uri-list (file drag format)
    GtkTargetEntry targets[] = {
        { const_cast<char*>("text/uri-list"), 0, 0 }
    };
    void* targetList = gtk.gtk_target_list_new(targets, 1);
    if (!targetList) {
        gtk.gtk_widget_destroy(widget);
        return false;
    }

    // Create a synthetic button press event
    // GDK_BUTTON_PRESS = 4 in GTK3
    constexpr int GDK_BUTTON_PRESS = 4;
    GdkEvent* event = nullptr;
    if (gtk.gdk_event_new) {
        event = gtk.gdk_event_new(GDK_BUTTON_PRESS);
    }

    // Begin the drag operation
    // GDK_ACTION_COPY = 1, GDK_ACTION_MOVE = 2
    constexpr int GDK_ACTION_COPY = 1 << 1;
    GdkDragContext* context = gtk.gtk_drag_begin_with_coordinates(
        widget,
        targetList,
        GDK_ACTION_COPY,
        event,
        static_cast<int>(iconBounds.x),
        static_cast<int>(iconBounds.y)
    );

    // Clean up event
    if (event && gtk.gdk_event_free) {
        gtk.gdk_event_free(event);
    }

    // Clean up target list
    if (gtk.gtk_target_list_unref) {
        gtk.gtk_target_list_unref(targetList);
    }

    // Process GTK events to keep the drag operation running
    // The widget will be destroyed in the drag-end callback
    if (context && gtk.gtk_events_pending && gtk.gtk_main_iteration) {
        while (gtk.gtk_events_pending()) {
            gtk.gtk_main_iteration();
        }
    }

    return context != nullptr;
}

//------------------------------------------------------------------------------
// Popup Menu
//------------------------------------------------------------------------------

MenuSelection DialogContext::showPopupMenu(
    PopupMenu& menu,
    float x,
    float y,
    PopupMenuCallback callback)
{
    (void)menu;
    (void)x;
    (void)y;
    // TODO: Implement using GTK menu or xdg-desktop-portal
    MenuSelection result;
    if (callback) {
        callback(result);
    }
    return result;
}

MenuSelection DialogContext::showPopupMenuAnchored(
    PopupMenu& menu,
    const Rect& anchor,
    bool preferBelow,
    PopupMenuCallback callback)
{
    (void)menu;
    (void)anchor;
    (void)preferBelow;
    // TODO: Implement using GTK menu or xdg-desktop-portal
    MenuSelection result;
    if (callback) {
        callback(result);
    }
    return result;
}

} // namespace mgfx::dialogs
