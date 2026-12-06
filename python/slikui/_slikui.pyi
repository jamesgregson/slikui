"""slikui Python bindings - thin layer over the C++20 UI library."""

from collections.abc import Callable, Sequence
import enum
from typing import Annotated, overload

import numpy
from numpy.typing import NDArray

from slikui._py.builder import (
    _init_subclass as __init_subclass__,
    container_add as add,
    context_set_root as set_root
)


from typing import TypeVar
_W = TypeVar("_W", bound="Widget")

def set_leak_warnings(enabled: bool) -> None: ...

class Vec2:
    def __init__(self, x: float = 0.0, y: float = 0.0) -> None: ...

    @property
    def x(self) -> float: ...

    @x.setter
    def x(self, arg: float, /) -> None: ...

    @property
    def y(self) -> float: ...

    @y.setter
    def y(self, arg: float, /) -> None: ...

    def __eq__(self, other: Vec2) -> bool: ...

    def __repr__(self) -> str: ...

class Color:
    def __init__(self, r: int = 0, g: int = 0, b: int = 0, a: int = 255) -> None: ...

    @property
    def r(self) -> int: ...

    @r.setter
    def r(self, arg: int, /) -> None: ...

    @property
    def g(self) -> int: ...

    @g.setter
    def g(self, arg: int, /) -> None: ...

    @property
    def b(self) -> int: ...

    @b.setter
    def b(self, arg: int, /) -> None: ...

    @property
    def a(self) -> int: ...

    @a.setter
    def a(self, arg: int, /) -> None: ...

    @staticmethod
    def from_hex(rgb: int, alpha: int = 255) -> Color: ...

    @staticmethod
    def from_float(r: float, g: float, b: float, a: float = 1.0) -> Color:
        """Channels as 0..1 floats (Color() itself takes 0..255 ints)."""

    def with_alpha(self, alpha: float) -> Color: ...

    def faded(self, f: float) -> Color: ...

    def lerp(self, other: Color, t: float) -> Color: ...

    def to_abgr(self) -> int: ...

    def to_hsv(self) -> tuple:
        """(h, s, v) in [0,1]; h=0 for achromatic colors."""

    @staticmethod
    def from_hsv(h: float, s: float, v: float, alpha: int = 255) -> Color:
        """h wraps; s/v clamp to [0,1]."""

    @staticmethod
    def black() -> Color: ...

    @staticmethod
    def white() -> Color: ...

    def __eq__(self, other: Color) -> bool: ...

class Time:
    def __init__(self, now: float = 0.0, dt: float = 0.0) -> None: ...

    @property
    def now(self) -> float: ...

    @now.setter
    def now(self, arg: float, /) -> None: ...

    @property
    def dt(self) -> float: ...

    @dt.setter
    def dt(self, arg: float, /) -> None: ...

class Cursor(enum.Enum):
    Arrow = 0

    IBeam = 1

    Hand = 2

    Grab = 3

    Crosshair = 4

    ResizeH = 5

    ResizeV = 6

class PopupDir(enum.Enum):
    Below = 0

    Above = 1

    Right = 2

    Left = 3

class Icon(enum.Enum):
    Play = 0

    Pause = 1

    Stop = 2

    Record = 3

    StepForward = 4

    StepBack = 5

    Grid = 6

    Camera = 7

    Save = 8

    Folder = 9

    Refresh = 10

    Plus = 11

    Minus = 12

    Close = 13

    Check = 14

    ChevronLeft = 15

    ChevronRight = 16

    ChevronUp = 17

    ChevronDown = 18

    Eye = 19

    Gear = 20

    Search = 21

    Trash = 22

    Copy = 23

    Lock = 24

    Sun = 25

    ArrowLeft = 26

    ArrowRight = 27

    ArrowUp = 28

    ArrowDown = 29

    Home = 30

    Menu = 31

    MoreHorizontal = 32

    MoreVertical = 33

    ExternalLink = 34

    Maximize = 35

    Minimize = 36

    Edit = 37

    Cut = 38

    Paste = 39

    Undo = 40

    Redo = 41

    Link = 42

    Filter = 43

    Sort = 44

    DragHandle = 45

    File = 46

    FolderOpen = 47

    Download = 48

    Upload = 49

    Share = 50

    Print = 51

    ZoomIn = 52

    ZoomOut = 53

    List = 54

    EyeOff = 55

    Image = 56

    Sidebar = 57

    Layers = 58

    Info = 59

    Warning = 60

    Error = 61

    Help = 62

    Bell = 63

    Star = 64

    Heart = 65

    Pin = 66

    Bookmark = 67

    Flag = 68

    Tag = 69

    FastForward = 70

    Rewind = 71

    Repeat = 72

    Shuffle = 73

    Volume = 74

    Mute = 75

    Mic = 76

    Music = 77

    Unlock = 78

    Moon = 79

    User = 80

    Mail = 81

    Calendar = 82

    Clock = 83

    Globe = 84

    Power = 85

    Code = 86

    Terminal = 87

    Pan = 88

    RotateX = 89

    RotateY = 90

    RotateZ = 91

    RotateFree = 92

    Vertex = 93

    Edge = 94

    Face = 95

    Cube = 96

    Sphere = 97

    Cylinder = 98

    Cone = 99

    Plane = 100

    Mesh = 101

    Wireframe = 102

    Solid = 103

    Texture = 104

    Material = 105

    UV = 106

    Normal = 107

    Modifier = 108

    Light = 109

    Bone = 110

    Keyframe = 111

    Curve = 112

    Extrude = 113

    Scale = 114

    Axes = 115

    Snap = 116

    Pivot = 117

    Hierarchy = 118

    Torus = 119

    Brush = 120

    Eraser = 121

    Fill = 122

    Eyedropper = 123

    Airbrush = 124

    Select = 125

    Lasso = 126

    MagicWand = 127

    Crop = 128

    Gradient = 129

    Palette = 130

    Text = 131

    Stamp = 132

    Blur = 133

    Pointer = 134

    DirectSelect = 135

    Pen = 136

    Rectangle = 137

    Ellipse = 138

    Polygon = 139

    Line = 140

    Union = 141

    Subtract = 142

    Intersect = 143

    AlignLeft = 144

    AlignCenter = 145

    AlignRight = 146

    AlignTop = 147

    AlignMiddle = 148

    AlignBottom = 149

    Group = 150

    Ungroup = 151

    BringForward = 152

    SendBackward = 153

    FlipH = 154

    FlipV = 155

class CrossMode(enum.Enum):
    Stretch = 0

    Center = 2

    Start = 1

class Rect:
    def __init__(self, x: float = 0.0, y: float = 0.0, w: float = 0.0, h: float = 0.0) -> None: ...

    @property
    def x(self) -> float: ...

    @x.setter
    def x(self, arg: float, /) -> None: ...

    @property
    def y(self) -> float: ...

    @y.setter
    def y(self, arg: float, /) -> None: ...

    @property
    def w(self) -> float: ...

    @w.setter
    def w(self, arg: float, /) -> None: ...

    @property
    def h(self) -> float: ...

    @h.setter
    def h(self, arg: float, /) -> None: ...

    def contains(self, p: Vec2) -> bool: ...

    def inflate(self, dx: float, dy: float) -> Rect: ...

    def right(self) -> float: ...

    def bottom(self) -> float: ...

    def center(self) -> Vec2: ...

    def __eq__(self, other: Rect) -> bool: ...

    def __repr__(self) -> str: ...

class Size:
    def __init__(self, w: float = 0.0, h: float = 0.0) -> None: ...

    @property
    def w(self) -> float: ...

    @w.setter
    def w(self, arg: float, /) -> None: ...

    @property
    def h(self) -> float: ...

    @h.setter
    def h(self, arg: float, /) -> None: ...

    def __eq__(self, other: Size) -> bool: ...

    def __repr__(self) -> str: ...

class Constraints:
    @overload
    def __init__(self) -> None: ...

    @overload
    def __init__(self, min: Vec2, max: Vec2) -> None: ...

    @property
    def min(self) -> Vec2: ...

    @min.setter
    def min(self, arg: Vec2, /) -> None: ...

    @property
    def max(self) -> Vec2: ...

    @max.setter
    def max(self, arg: Vec2, /) -> None: ...

    @staticmethod
    def loose(maximum: Vec2 = ...) -> Constraints: ...

    @staticmethod
    def tight(size: Size) -> Constraints: ...

    def clamp(self, size: Size) -> Size: ...

    @property
    def is_bounded_x(self) -> bool: ...

    @property
    def is_bounded_y(self) -> bool: ...

class Key(enum.Enum):
    Unknown = 0

    Enter = 1

    Tab = 2

    Backspace = 3

    Delete = 4

    Escape = 5

    Space = 6

    Apostrophe = 7

    Comma = 8

    Minus = 9

    Period = 10

    Slash = 11

    Left = 12

    Right = 13

    Up = 14

    Down = 15

    Home = 16

    End = 17

    PageUp = 18

    PageDown = 19

    Insert = 20

    CapsLock = 21

    F1 = 22

    F2 = 23

    F3 = 24

    F4 = 25

    F5 = 26

    F6 = 27

    F7 = 28

    F8 = 29

    F9 = 30

    F10 = 31

    F11 = 32

    F12 = 33

    A = 34

    B = 35

    C = 36

    D = 37

    E = 38

    F = 39

    G = 40

    H = 41

    I = 42

    J = 43

    K = 44

    L = 45

    M = 46

    N = 47

    O = 48

    P = 49

    Q = 50

    R = 51

    S = 52

    T = 53

    U = 54

    V = 55

    W = 56

    X = 57

    Y = 58

    Z = 59

    Num0 = 60

    Num1 = 61

    Num2 = 62

    Num3 = 63

    Num4 = 64

    Num5 = 65

    Num6 = 66

    Num7 = 67

    Num8 = 68

    Num9 = 69

    Equal = 70

    LeftBracket = 71

    RightBracket = 72

    Backslash = 73

    Semicolon = 74

    Grave = 75

    Kp0 = 76

    Kp1 = 77

    Kp2 = 78

    Kp3 = 79

    Kp4 = 80

    Kp5 = 81

    Kp6 = 82

    Kp7 = 83

    Kp8 = 84

    Kp9 = 85

    KpDecimal = 86

    KpDivide = 87

    KpMultiply = 88

    KpSubtract = 89

    KpAdd = 90

    KpEqual = 91

class Mod(enum.IntEnum):
    ModNone = 0

    ModShift = 1

    ModCtrl = 2

    ModAlt = 4

    ModSuper = 8

class MouseButton(enum.IntEnum):
    MouseLeft = 0

    MouseMiddle = 1

    MouseRight = 2

class EventType(enum.IntEnum):
    """
    Event kinds. Context-synthesized (never sent by hosts): Click, DoubleClick, MouseEnter, MouseLeave, FocusGained; FocusLost is both host->Context (app lost focus) and Context->widget (this widget lost focus).
    """

    MouseMove = 0

    MousePress = 1

    MouseRelease = 2

    Scroll = 3

    KeyPress = 4

    KeyRelease = 5

    TextInput = 6

    FocusLost = 7

    FrameResize = 8

    Click = 9

    DoubleClick = 10

    MouseEnter = 11

    MouseLeave = 12

    FocusGained = 13

    PopupClosed = 14

class Event:
    def __init__(self, type: EventType) -> None: ...

    @property
    def type(self) -> EventType: ...

    @type.setter
    def type(self, arg: EventType, /) -> None: ...

    @property
    def pos(self) -> Vec2: ...

    @pos.setter
    def pos(self, arg: Vec2, /) -> None: ...

    @property
    def delta(self) -> Vec2: ...

    @delta.setter
    def delta(self, arg: Vec2, /) -> None: ...

    @property
    def scroll(self) -> Vec2: ...

    @scroll.setter
    def scroll(self, arg: Vec2, /) -> None: ...

    @property
    def button(self) -> int: ...

    @button.setter
    def button(self, arg: int, /) -> None: ...

    @property
    def key(self) -> Key: ...

    @key.setter
    def key(self, arg: Key, /) -> None: ...

    @property
    def codepoint(self) -> int: ...

    @codepoint.setter
    def codepoint(self, arg: int, /) -> None: ...

    @property
    def mods(self) -> int: ...

    @mods.setter
    def mods(self, arg: int, /) -> None: ...

    @property
    def clicks(self) -> int:
        """
        Consecutive-click count on MousePress/MouseRelease/Click (1, 2, 3...); 0 on other events.
        """

    @clicks.setter
    def clicks(self, arg: int, /) -> None: ...

    @property
    def repeat(self) -> bool:
        """KeyPress generated by key auto-repeat."""

    @repeat.setter
    def repeat(self, arg: bool, /) -> None: ...

    @property
    def shift(self) -> bool: ...

    @property
    def ctrl(self) -> bool: ...

    @property
    def alt(self) -> bool: ...

    @property
    def super(self) -> bool: ...

    @property
    def shortcut_mod(self) -> bool:
        """Ctrl, or Cmd on macOS: the copy/paste chord modifier."""

    def __repr__(self) -> str: ...

    MULTI_CLICK_TIME: float = 0.4

    MULTI_CLICK_SLOP: float = 4.0

class FileDropEvent:
    """
    A file drag or drop as a host reports it; Context.handle(drop) applies it. GlfwInput / SdlInput queue these among their events.
    """

    def __init__(self, kind: FileDropEvent.Kind = FileDropEvent.Kind.Drop, pos: Vec2 | tuple[float, float] = ..., paths: Sequence[str] = []) -> None: ...

    class Kind(enum.Enum):
        Over = 0
        """Files are being dragged at pos (SDL3)."""

        Drop = 1
        """paths were dropped at pos."""

        End = 2
        """The drag left the window or was cancelled."""

    @property
    def kind(self) -> FileDropEvent.Kind: ...

    @kind.setter
    def kind(self, arg: FileDropEvent.Kind, /) -> None: ...

    @property
    def pos(self) -> Vec2: ...

    @pos.setter
    def pos(self, arg: Vec2, /) -> None: ...

    @property
    def paths(self) -> list[str]: ...

    @paths.setter
    def paths(self, arg: Sequence[str], /) -> None: ...

    def __repr__(self) -> str: ...

class TexFormat(enum.Enum):
    Alpha8 = 0

    Rgba8 = 1

class TexUpload:
    @property
    def id(self) -> int: ...

    @property
    def width(self) -> int: ...

    @property
    def height(self) -> int: ...

    @property
    def format(self) -> TexFormat: ...

    @property
    def pixels(self) -> NDArray[numpy.uint8]: ...

class DrawCmdType(enum.Enum):
    Rect = 0

    Line = 1

    Glyph = 2

    Image = 3

    ClipPush = 4

    ClipPop = 5

class DrawCmd:
    def __init__(self) -> None: ...

    @property
    def type(self) -> DrawCmdType: ...

    @property
    def rect(self) -> Rect: ...

    @property
    def radius(self) -> float: ...

    @property
    def thickness(self) -> float: ...

    @property
    def hollow(self) -> bool: ...

    @property
    def color(self) -> Color: ...

    @property
    def tex_id(self) -> int: ...

    @property
    def uv(self) -> Rect: ...

class DrawList:
    def __init__(self) -> None:
        """
        An empty list: record drawing into it once, then replay it each frame with env.list.append(recorded, offset).
        """

    def rect(self, rect: Rect, color: Color, radius: float = 0.0) -> None: ...

    def hollow_rect(self, rect: Rect, color: Color, width: float, radius: float = 0.0) -> None: ...

    def line(self, a: Vec2, b: Vec2, color: Color, thickness: float = 1.0) -> None: ...

    def circle(self, center: Vec2, radius: float, color: Color) -> None: ...

    def image(self, dst: Rect, tex_id: int, uv: Rect) -> None: ...

    def glyph(self, dst: Rect, tex_id: int, uv: Rect, color: Color) -> None: ...

    def push_clip(self, rect: Rect) -> None: ...

    def pop_clip(self) -> None: ...

    def clear(self) -> None: ...

    def reserve(self, n: int) -> None: ...

    @property
    def clip_balanced(self) -> bool:
        """Every push_clip has its pop_clip."""

    def append(self, other: DrawList, offset: Vec2 = ...) -> None:
        """
        Append every command of `other`, moved by `offset` - one call to replay a recorded list (e.g. cached static drawing).
        """

    def extend(self, array: NDArray[numpy.void], offset: Vec2 = ...) -> None:
        """
        Append commands from a DRAWCMD_DTYPE array (as_array()'s format), moved by `offset`. Validated: command types, flags, clip balance.
        """

    def as_array(self) -> NDArray[numpy.void]: ...

    @property
    def commands(self) -> list[DrawCmd]: ...

    @property
    def size(self) -> int: ...

    def __len__(self) -> int: ...

    def __getitem__(self, arg: int, /) -> DrawCmd: ...

    def __iter__(self) -> object: ...

class FontStyle(enum.Enum):
    Regular = 0

    Bold = 1

    Italic = 2

    BoldItalic = 3

class TextAlign(enum.Enum):
    Left = 0

    Center = 1

    Right = 2

class TextVAlign(enum.Enum):
    Top = 0

    Middle = 1

    Baseline = 2

    Bottom = 3

class TextOverflow(enum.Enum):
    Visible = 0

    Clip = 1

    Ellipsis = 2

class TextMetrics:
    @property
    def ascent(self) -> float: ...

    @property
    def descent(self) -> float: ...

    @property
    def line_height(self) -> float: ...

    def __repr__(self) -> str: ...

class TextBlock:
    @property
    def size(self) -> Size: ...

    @property
    def line_count(self) -> int: ...

    @property
    def line_height(self) -> float: ...

    @property
    def text(self) -> str: ...

    @property
    def empty(self) -> bool: ...

    @property
    def align(self) -> TextAlign: ...

    @property
    def color(self) -> Color: ...

    def hit_test(self, pos: Vec2) -> int:
        """Index of the caret position nearest `pos` (block-local)."""

    def caret_rect(self, index: int) -> Rect:
        """Caret rectangle before str index `index` (block-local)."""

    def selection_rects(self, start: int, end: int) -> list[Rect]:
        """Highlight rectangles for str indices [start, end), one per line."""

class SystemFont:
    @property
    def path(self) -> str: ...

    @property
    def face(self) -> int: ...

    def __bool__(self) -> bool: ...

    def __repr__(self) -> str: ...

class PaintEnv:
    def text(self, pos: Vec2, text: str, *, font: str = '', size: float = 0.0, color: Color | None = None, bold: bool = False, italic: bool = False, underline: bool = False, strike: bool = False, align: TextAlign | str = TextAlign.Left, valign: TextVAlign | str = TextVAlign.Top, wrap: bool = False, max_width: float = 0.0, overflow: TextOverflow | str = TextOverflow.Visible) -> Rect:
        """
        Draw `text` anchored at `pos` (top-left by default; align/valign
        move the anchor). Returns the Rect the text occupies.
        """

    def text_in(self, rect: Rect, text: str, *, font: str = '', size: float = 0.0, color: Color | None = None, bold: bool = False, italic: bool = False, underline: bool = False, strike: bool = False, align: TextAlign | str = TextAlign.Left, valign: TextVAlign | str = TextVAlign.Top, wrap: bool = False, max_width: float = 0.0, overflow: TextOverflow | str = TextOverflow.Visible) -> Rect:
        """
        Draw `text` inside `rect`, aligned per align/valign; wrap=True wraps
        to the rect width. Returns the Rect the text occupies.
        """

    def draw(self, block: TextBlock, pos: Vec2, color: Color | None = None) -> None:
        """Draw a kept TextBlock with its top-left at `pos`."""

    @property
    def list(self) -> DrawList: ...

    @property
    def visible_rect(self) -> Rect:
        """
        The part of the frame this widget's drawing can show through (window narrowed by enclosing clips, e.g. a ScrollArea viewport). Skip drawing outside it.
        """

    @property
    def theme(self) -> Theme: ...

class IRenderSink:
    pass

class RenderSink(IRenderSink):
    def __init__(self) -> None: ...

    def release(self, tex_id: int) -> None: ...

class GpuKind(enum.Enum):
    Rect = 0

    Glyph = 1

    Image = 2

    Line = 3

class GpuBatcher:
    """
    Turns a DrawList into GPU-ready arrays: one 20-float instance per drawable command and scissor/texture batches. See docs/guide/backends.md.
    """

    def __init__(self) -> None: ...

    def build(self, list: DrawList, frame: Vec2, scale: float = 1.0) -> tuple[Annotated[NDArray[numpy.float32], dict(shape=(None, 20))], Annotated[NDArray[numpy.int32], dict(shape=(None, 7))]]:
        """
        Rebuild for one frame. Returns read-only zero-copy views (instances (N, 20) float32, batches (M, 7) int32: first, count, tex_id, scissor x, y, w, h). They stay valid until the next build() on this batcher.
        """

    @property
    def framebuffer_width(self) -> int: ...

    @property
    def framebuffer_height(self) -> int: ...

    @property
    def scale(self) -> float: ...

GPU_VERTEX_SHADER: str = ...

GPU_FRAGMENT_SHADER: str = ...

class Target:
    @overload
    def __init__(self, width: int, height: int) -> None: ...

    @overload
    def __init__(self, pixels: Annotated[NDArray[numpy.uint32], dict(shape=(None, None))]) -> None: ...

    @property
    def width(self) -> int: ...

    @property
    def height(self) -> int: ...

    def resize(self, width: int, height: int) -> None: ...

    def clear(self, color: Color) -> None: ...

    def pixels(self) -> Annotated[NDArray[numpy.uint32], dict(shape=(None, None))]: ...

class Sink(IRenderSink):
    def __init__(self, target: Target) -> None: ...

    def set_target(self, target: Target) -> None: ...

    def set_scale(self, scale: float) -> None: ...

    @property
    def scale(self) -> float: ...

    @property
    def texture_count(self) -> int: ...

class FileFilter:
    @overload
    def __init__(self) -> None: ...

    @overload
    def __init__(self, name: str, patterns: Sequence[str]) -> None: ...

    @property
    def name(self) -> str: ...

    @name.setter
    def name(self, arg: str, /) -> None: ...

    @property
    def patterns(self) -> list[str]:
        """Globs (`*`, `?`, case-insensitive), e.g. ['*.png', '*.jpg']."""

    @patterns.setter
    def patterns(self, arg: Sequence[str], /) -> None: ...

class FileDialogOptions:
    def __init__(self) -> None: ...

    @property
    def mode(self) -> FileBrowser.Mode: ...

    @mode.setter
    def mode(self, arg: FileBrowser.Mode, /) -> None: ...

    @property
    def title(self) -> str: ...

    @title.setter
    def title(self, arg: str, /) -> None: ...

    @property
    def start_dir(self) -> str: ...

    @start_dir.setter
    def start_dir(self, arg: str, /) -> None: ...

    @property
    def default_name(self) -> str: ...

    @default_name.setter
    def default_name(self, arg: str, /) -> None: ...

    @property
    def filters(self) -> list[FileFilter]: ...

    @filters.setter
    def filters(self, arg: Sequence[FileFilter], /) -> None: ...

    @property
    def multiple(self) -> bool: ...

    @multiple.setter
    def multiple(self, arg: bool, /) -> None: ...

def filter_extensions(filter: FileFilter) -> list[str]:
    """
    The extensions a filter's globs name ('*.png' -> 'png'); ['*'] when a pattern has none (every file).
    """

class Context:
    def __init__(self, sink: IRenderSink) -> None: ...

    def set_frame_size(self, width: float, height: float) -> None: ...

    @property
    def frame_size(self) -> Vec2: ...

    @overload
    def tick(self, time: Time) -> None: ...

    @overload
    def tick(self, now: float = 0.0, dt: float = 0.0) -> None: ...

    def render(self, clear: bool = True) -> None: ...

    def load_font_file(self, path: str) -> bool: ...

    def load_default_font(self) -> bool:
        """Load the bundled DejaVu Sans subset (always available)."""

    def add_font(self, family: str, path: str, style: FontStyle = FontStyle.Regular, face: int = 0) -> bool:
        """
        Register a font face under a family name ("body", "heading",
        "mono" or your own). face picks a .ttc face; -1 matches `style`.
        """

    def add_font_memory(self, family: str, data: bytes, style: FontStyle = FontStyle.Regular, face: int = 0) -> bool: ...

    def has_font(self, family: str) -> bool: ...

    def text_size(self, text: str, *, font: str = '', size: float = 0.0, color: Color | None = None, bold: bool = False, italic: bool = False, underline: bool = False, strike: bool = False, align: TextAlign | str = TextAlign.Left, valign: TextVAlign | str = TextVAlign.Top, wrap: bool = False, max_width: float = 0.0, overflow: TextOverflow | str = TextOverflow.Visible) -> Size:
        """Logical size of `text` drawn with these options (for measure())."""

    def text_metrics(self, *, font: str = '', size: float = 0.0, color: Color | None = None, bold: bool = False, italic: bool = False, underline: bool = False, strike: bool = False, align: TextAlign | str = TextAlign.Left, valign: TextVAlign | str = TextVAlign.Top, wrap: bool = False, max_width: float = 0.0, overflow: TextOverflow | str = TextOverflow.Visible) -> TextMetrics:
        """Ascent, descent and line height for a style."""

    def text_layout(self, text: str, wrap_width: float = 0.0, *, font: str = '', size: float = 0.0, color: Color | None = None, bold: bool = False, italic: bool = False, underline: bool = False, strike: bool = False, align: TextAlign | str = TextAlign.Left, valign: TextVAlign | str = TextVAlign.Top, wrap: bool = False, max_width: float = 0.0, overflow: TextOverflow | str = TextOverflow.Visible) -> TextBlock:
        """
        A kept TextBlock: draw with env.draw(); hit_test / caret_rect /
        selection_rects for interactive widgets.
        """

    def set_root_column(self) -> Column: ...

    def set_root_row(self) -> Row: ...

    def set_root_widget(self, widget: Widget) -> Widget: ...

    @property
    def theme(self) -> Theme: ...

    @theme.setter
    def theme(self, arg: Theme, /) -> None: ...

    def next_texture_id(self) -> int: ...

    def release_texture(self, tex_id: int) -> None: ...

    def invalidate_textures(self) -> None: ...

    def find(self, id: str) -> Widget: ...

    @overload
    def handle(self, event: Event) -> None: ...

    @overload
    def handle(self, drop: FileDropEvent) -> None:
        """Apply a host's FileDropEvent (drag over, drop, end)."""

    def set_focus(self, widget: Widget | None) -> None:
        """Move keyboard focus (None clears it); notifies both widgets."""

    @property
    def focused(self) -> Widget: ...

    @property
    def hovered(self) -> Widget: ...

    def open_menu_bar(self) -> bool:
        """
        Open the active layer's MenuBar from the keyboard, as F10 does: its menu opens with focus on the title, and focus returns when the menus close. False when there is no menu bar.
        """

    @property
    def focus_visible(self) -> bool:
        """
        True while focus rings show: after keyboard navigation (Tab, arrows, Home/End, PageUp/PageDown) until the next mouse press.
        """

    @focus_visible.setter
    def focus_visible(self, arg: bool, /) -> None: ...

    @property
    def root(self) -> Widget:
        """The root widget (None before set_root)."""

    def capture_mouse(self, widget: Widget) -> None:
        """
        Route every mouse event to `widget` until release_mouse - call on MousePress so a drag survives the pointer leaving it.
        """

    def release_mouse(self, widget: Widget) -> None: ...

    def add_shortcut(self, key: Key, mods: int, action: Callable[[], None]) -> Context:
        """
        Global accelerator: fires on key+mods (needs a modifier) before widget dispatch.
        """

    def clear_shortcuts(self) -> None: ...

    @overload
    def push_popup(self, widget: Widget, pos: Vec2) -> Widget:
        """
        Popup at a screen position. The context keeps the widget alive while it is open.
        """

    @overload
    def push_popup(self, widget: Widget, anchor: Widget, dir: PopupDir) -> Widget:
        """
        Popup anchored beside a widget (flips + clamps). The context keeps the widget alive while it is open.
        """

    def open_context_menu(self, menu: Menu, pos: Vec2) -> Widget:
        """
        Open a Menu as a floating popup at pos (the right-click path does this for widgets with set_context_menu).
        """

    def set_clipboard_source(self, source: Callable[[], str]) -> Context:
        """Host clipboard read callback; absent = clipboard ops are no-ops."""

    def set_clipboard_sink(self, sink: Callable[[str], None]) -> Context: ...

    def post(self, fn: Callable[[], None]) -> None:
        """
        Run fn on the UI thread at the start of the next tick. Safe to call from any thread.
        """

    def set_file_dialog_host(self, host: Callable[[FileDialogOptions, Callable[[Sequence[str]], None]], bool] | None) -> Context:
        """
        A host file chooser for show_file_dialog: host(options, done) -> bool. Return False to decline (the FileBrowser opens), or True and call done(paths) once, from any thread ([] = cancelled). None removes it.
        """

    def use_native_file_dialogs(self, parent: int = 0) -> bool:
        """
        Use the system file chooser for show_file_dialog (Windows IFileDialog, macOS NSOpenPanel, zenity/kdialog on Linux). parent: the native window handle to keep it over (HWND, NSWindow*), or 0. False when this platform has none. The GLFW and SDL attach_services call this.
        """

    def drop_files(self, pos: Vec2 | tuple[float, float], paths: Sequence[str]) -> bool:
        """
        Files dropped at pos (logical px): the nearest widget under it whose on_drop_files patterns match takes them, else on_files_dropped. True when one of them took the drop.
        """

    def drag_files_over(self, pos: Vec2 | tuple[float, float]) -> None:
        """
        Files are being dragged at pos (hosts that report it: SDL3); sets file_drag_target, which is highlighted.
        """

    def drag_files_end(self) -> None:
        """The drag left the window or was cancelled."""

    @property
    def file_drag_active(self) -> bool: ...

    @property
    def file_drag_target(self) -> Widget:
        """The widget files dragged now would go to, or None."""

    def on_files_dropped(self, fn: Callable[[Sequence[str], Vec2], None] | None) -> Context:
        """
        fn(paths, pos) for files dropped where no widget takes them; None removes it.
        """

    @property
    def drop_highlight(self) -> bool:
        """Accent outline over file_drag_target (default True)."""

    @drop_highlight.setter
    def drop_highlight(self, arg: bool, /) -> None: ...

    @property
    def host_dialog_open(self) -> bool:
        """
        True while a host file chooser is open; app input is blocked meanwhile.
        """

    def close_popups(self) -> None: ...

    def clear_tree(self) -> None: ...

    def wants_mouse(self, x: float, y: float) -> bool:
        """
        Host routing: should a pointer event at (x, y) go to the UI? True during a UI press/drag, with a modal dialog open, or over any popup, dialog or widget that is not mouse_transparent (Column/Row/Spacer let the pointer through to your scene).
        """

    def wants_keyboard(self) -> bool:
        """
        Host routing: should key events go to the UI? (a widget has focus, or a modal dialog is open)
        """

    @property
    def has_popups(self) -> bool: ...

    @property
    def toast_count(self) -> int: ...

    def toast(self, index: int) -> Widget: ...

    @property
    def popup_count(self) -> int: ...

    @property
    def tooltip_text(self) -> str:
        """Text of the tooltip showing now; '' when none is."""

    def popup(self, index: int) -> Widget: ...

    def set_cursor_host(self, host: Callable[[Cursor], None]) -> Context:
        """
        Host callback receiving a Cursor whenever the hovered widget requests a shape (GLFW attach sets the real cursor in C++).
        """

    def open_dialog(self, dialog: Dialog) -> Dialog:
        """
        Put a Dialog on the floating shell layer; the context keeps it alive while it is open. Modal dialogs dim the app and trap outside presses. Default position is centered.
        """

    def close_dialog(self, dialog: Dialog) -> None: ...

    @property
    def dialog_count(self) -> int: ...

    def dialog(self, index: int) -> Widget: ...

    def push_toast(self, text: str, seconds: float = 3.0, icon: Icon | None = None) -> Toast:
        """
        Transient corner notice, owned by the context; auto-dismisses after `seconds` (measured from the last tick's time).
        """

    def set_root(self, cls: type[_W], *args: object, **props: object) -> _W:
        """Replace the root widget: `set_root(slikui.Column, padding=16)`."""

class Widget:
    def __init__(self) -> None: ...

    def measure(self, constraints: Constraints) -> Size:
        """
        Override: intrinsic size under `constraints`; return constraints.clamp(Size(w, h)). Layout runs in Context.tick(), not render() - bounds are zero until the first tick.
        """

    def arrange(self, area: Rect) -> None:
        """
        Runs the C++ arrange (custom containers call this on their child after assigning their own bounds).
        """

    def paint(self, env: PaintEnv) -> None:
        """
        Override: append draw commands to env.list (rect, hollow_rect, line, circle, image, push_clip/pop_clip) using env.theme colors, in absolute coordinates (self.bounds). Painted BEFORE children; see paint_over for drawing on top of them.
        """

    def paint_over(self, env: PaintEnv) -> None:
        """
        Override: drawn AFTER (on top of) the children, outside this widget's clip_rect - decorations over wrapped widgets.
        """

    def clip_rect(self) -> Rect | None:
        """Override: Rect to clip the children to while painting, or None."""

    def attached(self, context: Context) -> None:
        """
        Override: called once when the widget joins a Context (when it is added to an attached parent, else on the next tick).
        """

    def theme_changed(self) -> None:
        """
        Override: called on the tick after Context.theme changed (UI scale, preset, palette or metrics); drop theme-derived caches.
        """

    def on_event(self, event: Event) -> bool:
        """
        Override: return True to consume. Mouse events (MouseMove, MousePress, MouseRelease, Click, DoubleClick, Scroll) reach the widget under the pointer - or the mouse-capture widget - and bubble to ancestors until consumed; every button is delivered (check event.button). Key events go to the focused widget (falling back to the hovered one) and bubble; KeyRelease only follows a KeyPress the widget tree received. TextInput needs focus (focusable() -> True). MouseEnter/MouseLeave and FocusGained/FocusLost go to the affected widget only. Use context.capture_mouse(self) on press so a drag keeps receiving moves and the release outside your bounds.
        """

    def tick(self, time: Time) -> None:
        """
        Override: per-frame update; time.now / time.dt in seconds. Use this clock, not wall time, for animation.
        """

    def stretch_cross(self) -> bool: ...

    def expands_main(self) -> bool: ...

    def set_expand(self, value: bool = True) -> Widget:
        """
        Share leftover main-axis space in a Column/Row (like Spacer) - e.g. a ScrollArea filling the rest of a Column. Builder kwarg: expand=True.
        """

    @property
    def expand(self) -> bool: ...

    def mouse_transparent(self) -> bool:
        """
        True for pure layout that paints nothing: Context.wants_mouse lets the pointer through it to the host's scene. Override to return True in a custom widget that only arranges children.
        """

    def focusable(self) -> bool: ...

    def draws_own_focus(self) -> bool:
        """
        Override to return True when paint() already shows keyboard focus: no focus ring is drawn over the widget then. The ring shows while context.focus_visible (after Tab / arrow keys).
        """

    def tooltip_at(self, pos: Vec2) -> str:
        """
        Override: tooltip text for the pointer at `pos` ('' = none); default the set_tooltip text. Asked each tick while hovered - new text swaps a showing tooltip, '' closes it.
        """

    def widget_type(self) -> str: ...

    @property
    def id(self) -> str: ...

    @id.setter
    def id(self, arg: str, /) -> None: ...

    @property
    def visible(self) -> bool: ...

    @visible.setter
    def visible(self, arg: bool, /) -> None: ...

    @property
    def enabled(self) -> bool: ...

    @enabled.setter
    def enabled(self, arg: bool, /) -> None: ...

    @property
    def focused(self) -> bool:
        """True while this widget holds keyboard focus."""

    @property
    def context(self) -> Context:
        """
        The Context this widget is attached to (None until the first tick after it joined a tree).
        """

    def request_focus(self) -> None:
        """Give this widget keyboard focus (it receives FocusGained)."""

    def on_drop_files(self, fn: Callable[[Sequence[str]], None] | None, patterns: Sequence[str] = []) -> Widget:
        """
        fn(paths) for files dropped on this widget or inside it. patterns: globs on the file name (['*.png']; empty: every path) - fn gets the matching paths, and a drop with none moves on outward. None stops taking drops.
        """

    @property
    def accepts_file_drops(self) -> bool: ...

    @property
    def drop_patterns(self) -> list[str]: ...

    def paints_drop_highlight(self) -> bool:
        """
        Override to return True when the widget draws its own drag-over state (check ctx.file_drag_target); the Context outline is then skipped.
        """

    def set_cursor(self, cursor: Cursor) -> Widget:
        """Cursor shape requested while hovered (needs a cursor host)."""

    @property
    def type(self) -> str: ...

    @property
    def tooltip(self) -> str: ...

    @property
    def bounds(self) -> Rect:
        """
        Readable always; writable for custom widgets that implement arrange() (the C++ side assigns bounds via Widget::arrange, which Python overrides).
        """

    @bounds.setter
    def bounds(self, arg: Rect, /) -> None: ...

    @property
    def children(self) -> list: ...

    def find(self, id: str) -> Widget: ...

    def remove(self, child: Widget) -> bool:
        """
        Detach and destroy a direct child and its subtree (ScrollArea: a child of its content). False if `child` is not a direct child. Safe from event handlers and callbacks. Afterwards, handles to removed built-in widgets are invalid - drop them; a removed custom widget object survives (empty) and may be added again.
        """

    def clear_children(self) -> None:
        """remove() every child."""

    def set_context_menu(self, menu: Menu | None) -> Widget:
        """
        Right-click target for this widget and its subtree (None clears it). Borrowed: keep the Menu alive on the Python side.
        """

    def set_tooltip(self, text: str) -> Widget: ...

    def add_widget(self, widget: Widget) -> Widget: ...

    def add_column(self) -> Column: ...

    def add_row(self) -> Row: ...

    def add_spacer(self) -> Spacer: ...

    def add_divider(self, horizontal: bool = True) -> Divider: ...

    def add_panel(self) -> Panel: ...

    def add_expander(self, title: str = '') -> Expander: ...

    def add_accordion(self) -> Accordion: ...

    def add_label(self, text: str = '') -> Label: ...

    def add_button(self, text: str = '') -> Button: ...

    def add_checkbox(self, label: str = '', checked: bool = False) -> Checkbox: ...

    def add_radio(self, label: str = '', checked: bool = False) -> Radio: ...

    def add_switch(self) -> Switch: ...

    def add_swatch(self, color: Color, is_selected: Callable, on_pick: Callable) -> Swatch: ...

    def add_slider(self, min: float = 0.0, max: float = 1.0) -> Slider: ...

    def add_dragvalue(self, value: float = 0.0) -> DragValue: ...

    def add_vec2edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec2Edit: ...

    def add_vec3edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec3Edit: ...

    def add_vec4edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec4Edit: ...

    def add_plot(self) -> Plot: ...

    def add_vec2pad(self) -> Vec2Pad: ...

    def add_treeview(self) -> TreeView: ...

    def add_table(self) -> Table: ...

    def add_propertygrid(self) -> PropertyGrid: ...

    def add_iconbutton(self, icon: Icon) -> IconButton: ...

    def add_toolbar(self) -> Toolbar: ...

    def add_menubar(self) -> MenuBar: ...

    def add_coloredit(self, color: Color = ...) -> ColorEdit: ...

    def add_segmented(self) -> Segmented: ...

    def add_groupbox(self, title: str) -> GroupBox: ...

    def add_searchbox(self) -> SearchBox: ...

    def add_statusbar(self) -> StatusBar: ...

    def add_logview(self) -> LogView: ...

    def add_imageview(self) -> ImageView: ...

    def add_compareview(self) -> CompareView: ...

    def add_progressbar(self) -> ProgressBar: ...

    def add_spinner(self) -> Spinner: ...

    def add_textfield(self) -> TextField: ...

    def add_textarea(self) -> TextArea: ...

    def add_scrollarea(self) -> ScrollArea: ...

    def add_listview(self) -> ListView: ...

    def add_tabs(self) -> Tabs: ...

    def add_dropdown(self) -> Dropdown: ...

    def add_dropzone(self, title: str = 'Drop files here') -> DropZone: ...

    def add_image(self, name: str) -> Image: ...

    def add_splitter(self, vertical: bool = False) -> Splitter: ...

    def add(self, cls: type[_W], *args: object, **props: object) -> _W:
        """
        Construct a child of type `cls` with `args` and apply each keyword
        as a setter: `add(slikui.Label, "hi", font_size=26)` calls
        set_font_size(26). Python subclasses of slikui.Widget are added via
        add_widget(). Returns the new child.
        """

class Container(Widget):
    @overload
    def set_padding(self, all: float) -> Container: ...

    @overload
    def set_padding(self, left: float, top: float, right: float, bottom: float) -> Container:
        """
        Per-side padding - e.g. right=0 so a ScrollArea's scrollbar sits at a pane's edge.
        """

    def set_gap(self, value: float) -> Container: ...

    def set_cross(self, value: CrossMode) -> Container: ...

class Column(Container):
    def __init__(self) -> None: ...

class Row(Container):
    def __init__(self) -> None: ...

class Spacer(Widget):
    pass

class Panel(Container):
    def __init__(self) -> None: ...

    def set_background(self, value: Color) -> Panel: ...

    def set_border(self, value: Color) -> Panel: ...

    def set_radius(self, value: float) -> Panel: ...

    @property
    def draw_border(self) -> bool: ...

    @draw_border.setter
    def draw_border(self, arg: bool, /) -> None: ...

class Divider(Widget):
    pass

class Swatch(Widget):
    def __init__(self, color: Color, is_selected: Callable, on_pick: Callable) -> None: ...

class ButtonVariant(enum.Enum):
    Default = 0

    Primary = 1

    Danger = 2

    Ghost = 3

class Label(Widget):
    def set_text(self, value: str) -> Label: ...

    def set_font_size(self, value: float) -> Label: ...

    def set_color(self, value: Color) -> Label: ...

    def set_wrap_width(self, value: float) -> Label: ...

    def set_font(self, value: str) -> Label: ...

    def set_bold(self, value: bool = True) -> Label: ...

    def set_italic(self, value: bool = True) -> Label: ...

    def set_underline(self, value: bool = True) -> Label: ...

    def set_strike(self, value: bool = True) -> Label: ...

    @property
    def text(self) -> str: ...

    @property
    def bold(self) -> bool: ...

    @property
    def italic(self) -> bool: ...

    @property
    def underline(self) -> bool: ...

    @property
    def strike(self) -> bool: ...

    @property
    def font(self) -> str: ...

    def set_align(self, value: TextAlign | str) -> Label:
        """
        Each line's place within the label's width: TextAlign or 'left' / 'center' / 'right'.
        """

    def set_valign(self, value: TextVAlign | str) -> Label:
        """
        The text's place within the label's height: TextVAlign or 'top' / 'middle' / 'bottom' ('baseline' acts like 'top').
        """

    @property
    def align(self) -> TextAlign: ...

    @property
    def valign(self) -> TextVAlign: ...

class Button(Widget):
    def set_text(self, value: str) -> Button: ...

    def set_variant(self, value: ButtonVariant) -> Button: ...

    @property
    def text(self) -> str: ...

    def set_padding(self, h: float, v: float) -> Button: ...

    def on_click(self, callback: Callable[[], None]) -> Button: ...

class Checkbox(Widget):
    def on_change(self, value: Callable[[bool], None]) -> Checkbox: ...

    def set_checked(self, value: bool, fire_callback: bool = False) -> Checkbox: ...

    @property
    def checked(self) -> bool: ...

class Radio(Widget):
    def on_change(self, value: Callable[[bool], None]) -> Radio: ...

    def set_checked(self, value: bool, fire_callback: bool = False) -> Radio: ...

    @property
    def checked(self) -> bool: ...

class Switch(Widget):
    def on_change(self, value: Callable[[bool], None]) -> Switch: ...

    def set_checked(self, value: bool, fire_callback: bool = False) -> Switch: ...

    @property
    def checked(self) -> bool: ...

class Slider(Widget):
    def on_change(self, value: Callable[[float], None]) -> Slider: ...

    def set_label(self, value: str) -> Slider: ...

    def set_format(self, value: str) -> Slider: ...

    def set_log_scale(self, value: bool) -> Slider: ...

    def set_step(self, value: float) -> Slider: ...

    def set_range(self, min: float, max: float) -> Slider: ...

    def set_value(self, value: float, fire_callback: bool = False) -> Slider: ...

    @property
    def value(self) -> float: ...

class ProgressBar(Widget):
    def set_value(self, value: float) -> ProgressBar: ...

class DragValue(Widget):
    def on_change(self, value: Callable[[float], None]) -> DragValue: ...

    def set_speed(self, value: float) -> DragValue: ...

    def set_step(self, value: float) -> DragValue: ...

    def set_int_mode(self, value: bool) -> DragValue: ...

    def set_prefix(self, value: str) -> DragValue: ...

    def set_suffix(self, value: str) -> DragValue: ...

    def set_format(self, value: Callable[[float], str]) -> DragValue: ...

    def set_value(self, value: float, fire_callback: bool = False) -> DragValue: ...

    def set_range(self, min: float, max: float) -> DragValue: ...

    @property
    def value(self) -> float: ...

class Vec2Edit(Widget):
    def __init__(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))], labels: str = 'XY') -> None: ...

    def set_labels(self, value: str) -> Vec2Edit: ...

    def on_change(self, value: Callable[[], None]) -> Vec2Edit: ...

    def set_range(self, min: float, max: float) -> Vec2Edit: ...

    def set_axis_range(self, axis: int, min: float, max: float) -> Vec2Edit: ...

    def set_int_mode(self, on: bool) -> Vec2Edit: ...

    def set_step(self, step: float) -> Vec2Edit: ...

class Vec3Edit(Widget):
    def __init__(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))], labels: str = 'XYZ') -> None: ...

    def set_labels(self, value: str) -> Vec3Edit: ...

    def on_change(self, value: Callable[[], None]) -> Vec3Edit: ...

    def set_range(self, min: float, max: float) -> Vec3Edit: ...

    def set_axis_range(self, axis: int, min: float, max: float) -> Vec3Edit: ...

    def set_int_mode(self, on: bool) -> Vec3Edit: ...

    def set_step(self, step: float) -> Vec3Edit: ...

class Vec4Edit(Widget):
    def __init__(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))], labels: str = 'XYZW') -> None: ...

    def set_labels(self, value: str) -> Vec4Edit: ...

    def on_change(self, value: Callable[[], None]) -> Vec4Edit: ...

    def set_range(self, min: float, max: float) -> Vec4Edit: ...

    def set_axis_range(self, axis: int, min: float, max: float) -> Vec4Edit: ...

    def set_int_mode(self, on: bool) -> Vec4Edit: ...

    def set_step(self, step: float) -> Vec4Edit: ...

class ColorEdit(Widget):
    def on_change(self, value: Callable[[Color], None]) -> ColorEdit: ...

    def set_color(self, color: Color, fire_callback: bool = False) -> ColorEdit: ...

    @property
    def color(self) -> Color: ...

class Segmented(Widget):
    def set_items(self, value: Sequence[str]) -> Segmented: ...

    def on_select(self, value: Callable[[int], None]) -> Segmented: ...

    def set_fill(self, value: bool = True) -> Segmented:
        """
        Span the parent instead of hugging the labels; segments share the width as evenly as their labels allow.
        """

    @property
    def fill(self) -> bool: ...

    def segment_rect(self, index: int) -> Rect:
        """
        Absolute rect of segment `index` (current layout); empty if out of range.
        """

    def set_selected(self, index: int, fire_callback: bool = False) -> Segmented: ...

    @property
    def selected(self) -> int: ...

class Menu(Panel):
    def __init__(self, title: str = '', id: str = '') -> None: ...

    def add_item(self, label: str, action: Callable[[], None], hint: str = '', enabled: bool = True) -> Menu: ...

    def add_checkable(self, label: str, is_checked: Callable[[], bool], toggle: Callable[[], None], hint: str = '', enabled: bool = True) -> Menu: ...

    def add_submenu(self, label: str, submenu: Menu, hint: str = '', enabled: bool = True) -> Menu:
        """Borrowed submenu: keep the Menu object alive on the Python side."""

    def add_separator(self) -> Menu: ...

    def set_min_width(self, w: float) -> Menu: ...

    def on_open(self, f: Callable[[], None]) -> Menu: ...

    def on_close(self, f: Callable[[], None]) -> Menu:
        """
        Fired when the menu leaves the screen for any reason, after the closing event (reopening from here is safe).
        """

    def open_for(self, anchor: Widget, dir: PopupDir = PopupDir.Below) -> None:
        """Push this menu onto the popup stack beside anchor."""

class MenuBar(Row):
    def __init__(self, id: str = '') -> None: ...

    def add_menu(self, title: str) -> Menu: ...

    def set_background(self, color: Color) -> MenuBar:
        """Fill behind the bar (default transparent: the window background)."""

class IconButton(Widget):
    def __init__(self, icon: Icon, id: str = '') -> None: ...

    def on_click(self, value: Callable[[], None]) -> IconButton: ...

    def set_focusable(self, value: bool) -> IconButton: ...

    def set_icon(self, icon: Icon) -> IconButton: ...

    def set_variant(self, variant: ButtonVariant) -> IconButton: ...

    def set_icon_px(self, px: float) -> IconButton: ...

    def set_icon_painter(self, painter: Callable[[DrawList, Rect, Color], None]) -> IconButton:
        """
        Custom icon: painter(list, area, color) draws into `list` inside the square `area` in `color` (the tint a built-in icon would get). `list` is valid only during the call. set_icon() switches back.
        """

    @property
    def has_icon_painter(self) -> bool: ...

    @property
    def icon(self) -> Icon: ...

    @property
    def variant(self) -> ButtonVariant: ...

class Plot(Widget):
    def __init__(self, id: str = '') -> None: ...

    def set_bars(self, value: bool) -> Plot: ...

    def set_fill(self, value: bool) -> Plot: ...

    def set_markers(self, value: bool) -> Plot: ...

    def set_series(self, ys: Annotated[NDArray[numpy.float32], dict(shape=(None,))], color: Color) -> Plot:
        """Single y-series with x = 0..n-1 (numpy float32, copied)."""

    def add_series(self, xs: Annotated[NDArray[numpy.float32], dict(shape=(None,))], ys: Annotated[NDArray[numpy.float32], dict(shape=(None,))], color: Color) -> Plot: ...

    def clear_series(self) -> Plot: ...

    def set_x_range(self, min: float, max: float) -> Plot: ...

    def set_y_range(self, min: float, max: float) -> Plot: ...

class Vec2Pad(Widget):
    def __init__(self, id: str = '') -> None: ...

    def on_change(self, value: Callable[[Vec2], None]) -> Vec2Pad: ...

    def set_value(self, value: Vec2, fire_callback: bool = False) -> Vec2Pad: ...

    def set_range(self, min: Vec2, max: Vec2) -> Vec2Pad:
        """Corner vectors: min corner, then max corner."""

    @property
    def value(self) -> Vec2: ...

class TreeView(Widget):
    def __init__(self, id: str = '') -> None: ...

    class Row:
        def __init__(self, label: str, depth: int = 0, expandable: bool = False, expanded: bool = True, tooltip: str = '') -> None: ...

        @property
        def label(self) -> str: ...

        @label.setter
        def label(self, arg: str, /) -> None: ...

        @property
        def depth(self) -> int: ...

        @depth.setter
        def depth(self, arg: int, /) -> None: ...

        @property
        def expandable(self) -> bool: ...

        @expandable.setter
        def expandable(self, arg: bool, /) -> None: ...

        @property
        def expanded(self) -> bool:
            """Initial open state of an expandable row (set_rows reads it)."""

        @expanded.setter
        def expanded(self, arg: bool, /) -> None: ...

        @property
        def tooltip(self) -> str:
            """Hover text; '' = the full label when the row shows it elided."""

        @tooltip.setter
        def tooltip(self, arg: str, /) -> None: ...

    def on_select(self, value: Callable[[int], None]) -> TreeView: ...

    def on_toggle(self, value: Callable[[int, bool], None]) -> TreeView: ...

    def on_activate(self, value: Callable[[int], None]) -> TreeView: ...

    def set_natural_width(self, width: float) -> TreeView:
        """
        Fixed natural width (logical px): no label is measured. 0 = widest visible row.
        """

    @property
    def natural_width(self) -> float: ...

    def row_rect(self, index: int) -> Rect:
        """
        Absolute rect of row `index` (current layout); empty when hidden under a collapsed parent or out of range.
        """

    def set_rows(self, rows: Sequence[TreeView.Row]) -> TreeView: ...

    def set_expanded(self, index: int, open: bool, fire_callback: bool = False) -> TreeView: ...

    def expanded(self, index: int) -> bool: ...

    def set_selected(self, index: int, fire_callback: bool = False) -> TreeView: ...

    @property
    def selected(self) -> int: ...

    @property
    def visible_count(self) -> int: ...

class Table(Widget):
    def __init__(self, id: str = '') -> None: ...

    class ColumnSpec:
        def __init__(self, title: str, width: float = 0.0, right_align: bool = False) -> None: ...

        @property
        def title(self) -> str: ...

        @title.setter
        def title(self, arg: str, /) -> None: ...

        @property
        def width(self) -> float: ...

        @width.setter
        def width(self, arg: float, /) -> None: ...

        @property
        def right_align(self) -> bool: ...

        @right_align.setter
        def right_align(self, arg: bool, /) -> None: ...

    def on_select(self, value: Callable[[int], None]) -> Table: ...

    def on_activate(self, value: Callable[[int], None]) -> Table: ...

    def row_rect(self, index: int) -> Rect:
        """Absolute rect of row `index` (current layout); empty if out of range."""

    def set_columns(self, columns: Sequence[Table.ColumnSpec]) -> Table: ...

    def set_rows(self, rows: Sequence[Sequence[str]]) -> Table: ...

    def set_selected(self, index: int, fire_callback: bool = False) -> Table: ...

    @property
    def selected(self) -> int: ...

class PropertyGrid(Column):
    def __init__(self, id: str = '') -> None: ...

    def add_column(self) -> Column: ...

    def add_row(self) -> Row: ...

    def add_spacer(self) -> Spacer: ...

    def add_divider(self, horizontal: bool = True) -> Divider: ...

    def add_panel(self) -> Panel: ...

    def add_expander(self, title: str = '') -> Expander: ...

    def add_accordion(self) -> Accordion: ...

    def add_label(self, text: str = '') -> Label: ...

    def add_button(self, text: str = '') -> Button: ...

    def add_checkbox(self, label: str = '', checked: bool = False) -> Checkbox: ...

    def add_radio(self, label: str = '', checked: bool = False) -> Radio: ...

    def add_switch(self) -> Switch: ...

    def add_swatch(self, color: Color, is_selected: Callable, on_pick: Callable) -> Swatch: ...

    def add_slider(self, min: float = 0.0, max: float = 1.0) -> Slider: ...

    def add_dragvalue(self, value: float = 0.0) -> DragValue: ...

    def add_vec2edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec2Edit: ...

    def add_vec3edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec3Edit: ...

    def add_vec4edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec4Edit: ...

    def add_plot(self) -> Plot: ...

    def add_vec2pad(self) -> Vec2Pad: ...

    def add_treeview(self) -> TreeView: ...

    def add_table(self) -> Table: ...

    def add_propertygrid(self) -> PropertyGrid: ...

    def add_iconbutton(self, icon: Icon) -> IconButton: ...

    def add_toolbar(self) -> Toolbar: ...

    def add_menubar(self) -> MenuBar: ...

    def add_coloredit(self, color: Color = ...) -> ColorEdit: ...

    def add_segmented(self) -> Segmented: ...

    def add_groupbox(self, title: str) -> GroupBox: ...

    def add_searchbox(self) -> SearchBox: ...

    def add_statusbar(self) -> StatusBar: ...

    def add_logview(self) -> LogView: ...

    def add_imageview(self) -> ImageView: ...

    def add_compareview(self) -> CompareView: ...

    def add_progressbar(self) -> ProgressBar: ...

    def add_spinner(self) -> Spinner: ...

    def add_textfield(self) -> TextField: ...

    def add_textarea(self) -> TextArea: ...

    def add_scrollarea(self) -> ScrollArea: ...

    def add_listview(self) -> ListView: ...

    def add_tabs(self) -> Tabs: ...

    def add_dropdown(self) -> Dropdown: ...

    def add_dropzone(self, title: str = 'Drop files here') -> DropZone: ...

    def add_image(self, name: str) -> Image: ...

    def add_splitter(self, vertical: bool = False) -> Splitter: ...

    def add_property(self, label: str, label_width: float = 110.0) -> PropertyRow:
        """Returns the row - add the editor widget into it."""

    def add_section(self, title: str, open: bool = False) -> PropertyGrid: ...

class PropertyRow(Widget):
    def add_column(self) -> Column: ...

    def add_row(self) -> Row: ...

    def add_spacer(self) -> Spacer: ...

    def add_divider(self, horizontal: bool = True) -> Divider: ...

    def add_panel(self) -> Panel: ...

    def add_expander(self, title: str = '') -> Expander: ...

    def add_accordion(self) -> Accordion: ...

    def add_label(self, text: str = '') -> Label: ...

    def add_button(self, text: str = '') -> Button: ...

    def add_checkbox(self, label: str = '', checked: bool = False) -> Checkbox: ...

    def add_radio(self, label: str = '', checked: bool = False) -> Radio: ...

    def add_switch(self) -> Switch: ...

    def add_swatch(self, color: Color, is_selected: Callable, on_pick: Callable) -> Swatch: ...

    def add_slider(self, min: float = 0.0, max: float = 1.0) -> Slider: ...

    def add_dragvalue(self, value: float = 0.0) -> DragValue: ...

    def add_vec2edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec2Edit: ...

    def add_vec3edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec3Edit: ...

    def add_vec4edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec4Edit: ...

    def add_plot(self) -> Plot: ...

    def add_vec2pad(self) -> Vec2Pad: ...

    def add_treeview(self) -> TreeView: ...

    def add_table(self) -> Table: ...

    def add_propertygrid(self) -> PropertyGrid: ...

    def add_iconbutton(self, icon: Icon) -> IconButton: ...

    def add_toolbar(self) -> Toolbar: ...

    def add_menubar(self) -> MenuBar: ...

    def add_coloredit(self, color: Color = ...) -> ColorEdit: ...

    def add_segmented(self) -> Segmented: ...

    def add_groupbox(self, title: str) -> GroupBox: ...

    def add_searchbox(self) -> SearchBox: ...

    def add_statusbar(self) -> StatusBar: ...

    def add_logview(self) -> LogView: ...

    def add_imageview(self) -> ImageView: ...

    def add_compareview(self) -> CompareView: ...

    def add_progressbar(self) -> ProgressBar: ...

    def add_spinner(self) -> Spinner: ...

    def add_textfield(self) -> TextField: ...

    def add_textarea(self) -> TextArea: ...

    def add_scrollarea(self) -> ScrollArea: ...

    def add_listview(self) -> ListView: ...

    def add_tabs(self) -> Tabs: ...

    def add_dropdown(self) -> Dropdown: ...

    def add_dropzone(self, title: str = 'Drop files here') -> DropZone: ...

    def add_image(self, name: str) -> Image: ...

    def add_splitter(self, vertical: bool = False) -> Splitter: ...

    def label(self) -> Label: ...

    def editor(self) -> Widget: ...

class Toolbar(Row):
    def __init__(self, id: str = '') -> None: ...

    def add_button(self, icon: Icon, on_click: Callable[[], None], tip: str = '') -> IconButton: ...

    def add_labeled_button(self, icon: Icon, label: str, on_click: Callable[[], None], tip: str = '') -> IconButton: ...

    def add_separator(self) -> None: ...

    def set_icon_px(self, px: float) -> Toolbar: ...

    def set_background(self, color: Color) -> Toolbar: ...

class Spinner(Widget):
    def set_speed(self, value: float) -> Spinner: ...

class TextField(Widget):
    @property
    def scroll_x(self) -> float:
        """Horizontal scroll of the text (logical px; 0 = start shown)."""

    def set_text(self, value: str, fire_callback: bool = False) -> TextField: ...

    @property
    def text(self) -> str: ...

    @text.setter
    def text(self, arg: str, /) -> None: ...

    def set_placeholder(self, value: str) -> TextField: ...

    def set_password(self, value: bool) -> TextField: ...

    def on_change(self, value: Callable[[str], None]) -> TextField: ...

    def on_submit(self, value: Callable[[str], None]) -> TextField: ...

class TextArea(Widget):
    def set_text(self, value: str, fire_callback: bool = False) -> TextArea: ...

    @property
    def text(self) -> str: ...

    @text.setter
    def text(self, arg: str, /) -> None: ...

    def set_placeholder(self, value: str) -> TextArea: ...

    def set_rows(self, value: float) -> TextArea: ...

    def on_change(self, value: Callable[[str], None]) -> TextArea: ...

class ScrollArea(Widget):
    @property
    def hint_w(self) -> float: ...

    @hint_w.setter
    def hint_w(self, arg: float, /) -> None: ...

    @property
    def hint_h(self) -> float: ...

    @hint_h.setter
    def hint_h(self, arg: float, /) -> None: ...

    def add_column(self) -> Column: ...

    def add_row(self) -> Row: ...

    def add_spacer(self) -> Spacer: ...

    def add_divider(self, horizontal: bool = True) -> Divider: ...

    def add_panel(self) -> Panel: ...

    def add_expander(self, title: str = '') -> Expander: ...

    def add_accordion(self) -> Accordion: ...

    def add_label(self, text: str = '') -> Label: ...

    def add_button(self, text: str = '') -> Button: ...

    def add_checkbox(self, label: str = '', checked: bool = False) -> Checkbox: ...

    def add_radio(self, label: str = '', checked: bool = False) -> Radio: ...

    def add_switch(self) -> Switch: ...

    def add_swatch(self, color: Color, is_selected: Callable, on_pick: Callable) -> Swatch: ...

    def add_slider(self, min: float = 0.0, max: float = 1.0) -> Slider: ...

    def add_dragvalue(self, value: float = 0.0) -> DragValue: ...

    def add_vec2edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec2Edit: ...

    def add_vec3edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec3Edit: ...

    def add_vec4edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec4Edit: ...

    def add_plot(self) -> Plot: ...

    def add_vec2pad(self) -> Vec2Pad: ...

    def add_treeview(self) -> TreeView: ...

    def add_table(self) -> Table: ...

    def add_propertygrid(self) -> PropertyGrid: ...

    def add_iconbutton(self, icon: Icon) -> IconButton: ...

    def add_toolbar(self) -> Toolbar: ...

    def add_menubar(self) -> MenuBar: ...

    def add_coloredit(self, color: Color = ...) -> ColorEdit: ...

    def add_segmented(self) -> Segmented: ...

    def add_groupbox(self, title: str) -> GroupBox: ...

    def add_searchbox(self) -> SearchBox: ...

    def add_statusbar(self) -> StatusBar: ...

    def add_logview(self) -> LogView: ...

    def add_imageview(self) -> ImageView: ...

    def add_compareview(self) -> CompareView: ...

    def add_progressbar(self) -> ProgressBar: ...

    def add_spinner(self) -> Spinner: ...

    def add_textfield(self) -> TextField: ...

    def add_textarea(self) -> TextArea: ...

    def add_scrollarea(self) -> ScrollArea: ...

    def add_listview(self) -> ListView: ...

    def add_tabs(self) -> Tabs: ...

    def add_dropdown(self) -> Dropdown: ...

    def add_dropzone(self, title: str = 'Drop files here') -> DropZone: ...

    def add_image(self, name: str) -> Image: ...

    def add_splitter(self, vertical: bool = False) -> Splitter: ...

    @property
    def content(self) -> Column: ...

    def set_content_insets(self, left: float, right: float) -> ScrollArea:
        """
        Viewport edge -> content spacing (default 2, 2); the scrollbar gutter is added on the right while scrolling.
        """

    def set_fit_content(self, max_height: float) -> ScrollArea:
        """
        Size to the content (up to max_height logical px; taller content scrolls) instead of hint_w / hint_h. 0 uses the hints.
        """

    @property
    def fit_content(self) -> float: ...

    @property
    def scroll_y(self) -> float: ...

    @property
    def max_scroll(self) -> float: ...

    def set_scroll_y(self, y: float) -> ScrollArea:
        """Content px above the viewport; applied (and clamped) at the next tick."""

    def scroll_to_top(self) -> ScrollArea: ...

    def scroll_to_bottom(self) -> ScrollArea: ...

    @overload
    def scroll_to(self, rect: Rect) -> float:
        """
        Least scroll that brings `rect` (absolute, current layout) into view, e.g. tree.row_rect(i). Returns how far the content moves up.
        """

    @overload
    def scroll_to(self, widget: Widget) -> float:
        """Reveal a laid-out descendant."""

class ListView(Widget):
    def set_items(self, value: Sequence[str]) -> ListView: ...

    def set_selected(self, value: int, fire_callback: bool = False) -> ListView: ...

    def on_select(self, value: Callable[[int], None]) -> ListView: ...

    def on_activate(self, value: Callable[[int], None]) -> ListView: ...

    def set_single_click_activate(self, value: bool) -> ListView: ...

    def set_multi_select(self, value: bool) -> ListView: ...

    def on_selection_change(self, value: Callable[[Sequence[int]], None]) -> ListView: ...

    def set_selection(self, rows: Sequence[int], fire_callback: bool = False) -> ListView:
        """
        Replace the selected rows (one row without multi-select); the last becomes the lead.
        """

    @property
    def multi_select(self) -> bool: ...

    @property
    def selection(self) -> list[int]:
        """The selected rows, ascending."""

    def is_selected(self, row: int) -> bool: ...

    @property
    def selected(self) -> int: ...

    def row_rect(self, index: int) -> Rect:
        """Absolute rect of item `index` (current layout); empty if out of range."""

class Tabs(Widget):
    def set_tabs(self, value: Sequence[str]) -> Tabs: ...

    def set_selected(self, value: int, fire_callback: bool = False) -> Tabs: ...

    def on_change(self, value: Callable[[int], None]) -> Tabs: ...

class Dropdown(Widget):
    def set_items(self, value: Sequence[str]) -> Dropdown: ...

    def set_placeholder(self, value: str) -> Dropdown: ...

    def set_selected(self, value: int, fire_callback: bool = False) -> Dropdown: ...

    def on_select(self, value: Callable[[int], None]) -> Dropdown: ...

    def set_max_visible_items(self, n: int) -> Dropdown:
        """
        Rows the popup shows before it scrolls (default 12; 0: as many as the window fits). Takes effect at the next open.
        """

    @property
    def max_visible_items(self) -> int: ...

    @property
    def selected(self) -> int: ...

    @property
    def popup_list(self) -> ListView:
        """The open popup's ListView, or None while closed."""

class Expander(Container):
    def set_open(self, value: bool, fire_callback: bool = False) -> Expander: ...

    def set_title(self, value: str) -> Expander: ...

    def on_toggle(self, value: Callable[[bool], None]) -> Expander: ...

    @property
    def open(self) -> bool: ...

class Accordion(Column):
    def set_exclusive(self, value: bool) -> Accordion: ...

    @property
    def exclusive(self) -> bool: ...

    def add_section(self, title: str, open: bool = False) -> Expander: ...

class Splitter(Widget):
    def __init__(self, vertical: bool = False, id: str = '') -> None: ...

    def set_fraction(self, fraction: float, fire_callback: bool = False) -> Splitter: ...

    def on_change(self, f: Callable[[float], None]) -> Splitter: ...

    @property
    def fraction(self) -> float: ...

    def add_column(self) -> Column: ...

    def add_row(self) -> Row: ...

    def add_spacer(self) -> Spacer: ...

    def add_divider(self, horizontal: bool = True) -> Divider: ...

    def add_panel(self) -> Panel: ...

    def add_expander(self, title: str = '') -> Expander: ...

    def add_accordion(self) -> Accordion: ...

    def add_label(self, text: str = '') -> Label: ...

    def add_button(self, text: str = '') -> Button: ...

    def add_checkbox(self, label: str = '', checked: bool = False) -> Checkbox: ...

    def add_radio(self, label: str = '', checked: bool = False) -> Radio: ...

    def add_switch(self) -> Switch: ...

    def add_swatch(self, color: Color, is_selected: Callable, on_pick: Callable) -> Swatch: ...

    def add_slider(self, min: float = 0.0, max: float = 1.0) -> Slider: ...

    def add_dragvalue(self, value: float = 0.0) -> DragValue: ...

    def add_vec2edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec2Edit: ...

    def add_vec3edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec3Edit: ...

    def add_vec4edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec4Edit: ...

    def add_plot(self) -> Plot: ...

    def add_vec2pad(self) -> Vec2Pad: ...

    def add_treeview(self) -> TreeView: ...

    def add_table(self) -> Table: ...

    def add_propertygrid(self) -> PropertyGrid: ...

    def add_iconbutton(self, icon: Icon) -> IconButton: ...

    def add_toolbar(self) -> Toolbar: ...

    def add_menubar(self) -> MenuBar: ...

    def add_coloredit(self, color: Color = ...) -> ColorEdit: ...

    def add_segmented(self) -> Segmented: ...

    def add_groupbox(self, title: str) -> GroupBox: ...

    def add_searchbox(self) -> SearchBox: ...

    def add_statusbar(self) -> StatusBar: ...

    def add_logview(self) -> LogView: ...

    def add_imageview(self) -> ImageView: ...

    def add_compareview(self) -> CompareView: ...

    def add_progressbar(self) -> ProgressBar: ...

    def add_spinner(self) -> Spinner: ...

    def add_textfield(self) -> TextField: ...

    def add_textarea(self) -> TextArea: ...

    def add_scrollarea(self) -> ScrollArea: ...

    def add_listview(self) -> ListView: ...

    def add_tabs(self) -> Tabs: ...

    def add_dropdown(self) -> Dropdown: ...

    def add_dropzone(self, title: str = 'Drop files here') -> DropZone: ...

    def add_image(self, name: str) -> Image: ...

    def add_splitter(self, vertical: bool = False) -> Splitter: ...

class ImageFit(enum.Enum):
    Stretch = 0

    Contain = 1

    Cover = 2

class Image(Widget):
    def set_fit(self, value: ImageFit) -> Image: ...

    def set_pixels(self, pixels: Annotated[NDArray[numpy.uint8], dict(shape=(None, None, None), writable=False)]) -> Image: ...

    def set_file(self, path: str) -> bool: ...

    def set_memory(self, data: bytes) -> bool: ...

    def set_size(self, w: float, h: float) -> Image: ...

    @property
    def width(self) -> int: ...

    @property
    def height(self) -> int: ...

class Dialog(Panel):
    def __init__(self, title: str, id: str = '') -> None: ...

    def content(self) -> Column:
        """The body column - add widgets here."""

    def set_title(self, title: str) -> Dialog: ...

    @property
    def title(self) -> str: ...

    def set_modal(self, modal: bool) -> Dialog: ...

    @property
    def modal(self) -> bool: ...

    def set_position(self, pos: Vec2) -> Dialog: ...

    def request_close(self) -> None: ...

    def on_close(self, callback: Callable[[], None]) -> Dialog: ...

    @property
    def close_button(self) -> IconButton: ...

class MessageBox(Dialog):
    def __init__(self, title: str, message: str, id: str = '') -> None: ...

    def add_button(self, label: str, action: Callable[[], None]) -> Button:
        """
        Right-aligned action button; the callback runs, then the message box closes.
        """

class GroupBox(Panel):
    def __init__(self, title: str, id: str = '') -> None: ...

    def add_column(self) -> Column: ...

    def add_row(self) -> Row: ...

    def add_spacer(self) -> Spacer: ...

    def add_divider(self, horizontal: bool = True) -> Divider: ...

    def add_panel(self) -> Panel: ...

    def add_expander(self, title: str = '') -> Expander: ...

    def add_accordion(self) -> Accordion: ...

    def add_label(self, text: str = '') -> Label: ...

    def add_button(self, text: str = '') -> Button: ...

    def add_checkbox(self, label: str = '', checked: bool = False) -> Checkbox: ...

    def add_radio(self, label: str = '', checked: bool = False) -> Radio: ...

    def add_switch(self) -> Switch: ...

    def add_swatch(self, color: Color, is_selected: Callable, on_pick: Callable) -> Swatch: ...

    def add_slider(self, min: float = 0.0, max: float = 1.0) -> Slider: ...

    def add_dragvalue(self, value: float = 0.0) -> DragValue: ...

    def add_vec2edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec2Edit: ...

    def add_vec3edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec3Edit: ...

    def add_vec4edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec4Edit: ...

    def add_plot(self) -> Plot: ...

    def add_vec2pad(self) -> Vec2Pad: ...

    def add_treeview(self) -> TreeView: ...

    def add_table(self) -> Table: ...

    def add_propertygrid(self) -> PropertyGrid: ...

    def add_iconbutton(self, icon: Icon) -> IconButton: ...

    def add_toolbar(self) -> Toolbar: ...

    def add_menubar(self) -> MenuBar: ...

    def add_coloredit(self, color: Color = ...) -> ColorEdit: ...

    def add_segmented(self) -> Segmented: ...

    def add_groupbox(self, title: str) -> GroupBox: ...

    def add_searchbox(self) -> SearchBox: ...

    def add_statusbar(self) -> StatusBar: ...

    def add_logview(self) -> LogView: ...

    def add_imageview(self) -> ImageView: ...

    def add_compareview(self) -> CompareView: ...

    def add_progressbar(self) -> ProgressBar: ...

    def add_spinner(self) -> Spinner: ...

    def add_textfield(self) -> TextField: ...

    def add_textarea(self) -> TextArea: ...

    def add_scrollarea(self) -> ScrollArea: ...

    def add_listview(self) -> ListView: ...

    def add_tabs(self) -> Tabs: ...

    def add_dropdown(self) -> Dropdown: ...

    def add_dropzone(self, title: str = 'Drop files here') -> DropZone: ...

    def add_image(self, name: str) -> Image: ...

    def add_splitter(self, vertical: bool = False) -> Splitter: ...

    def set_title(self, title: str) -> GroupBox: ...

    @property
    def title(self) -> str: ...

class SearchBox(Widget):
    def __init__(self, id: str = '') -> None: ...

    def on_change(self, value: Callable[[str], None]) -> SearchBox: ...

    def on_submit(self, value: Callable[[str], None]) -> SearchBox: ...

    def set_text(self, text: str, fire_callback: bool = False) -> SearchBox: ...

    @property
    def text(self) -> str: ...

    def set_placeholder(self, placeholder: str) -> SearchBox: ...

    def field(self) -> TextField: ...

    @property
    def clear_button(self) -> IconButton: ...

class StatusBar(Row):
    def __init__(self, id: str = '') -> None: ...

    def add_column(self) -> Column: ...

    def add_row(self) -> Row: ...

    def add_spacer(self) -> Spacer: ...

    def add_divider(self, horizontal: bool = True) -> Divider: ...

    def add_panel(self) -> Panel: ...

    def add_expander(self, title: str = '') -> Expander: ...

    def add_accordion(self) -> Accordion: ...

    def add_label(self, text: str = '') -> Label: ...

    def add_button(self, text: str = '') -> Button: ...

    def add_checkbox(self, label: str = '', checked: bool = False) -> Checkbox: ...

    def add_radio(self, label: str = '', checked: bool = False) -> Radio: ...

    def add_switch(self) -> Switch: ...

    def add_swatch(self, color: Color, is_selected: Callable, on_pick: Callable) -> Swatch: ...

    def add_slider(self, min: float = 0.0, max: float = 1.0) -> Slider: ...

    def add_dragvalue(self, value: float = 0.0) -> DragValue: ...

    def add_vec2edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec2Edit: ...

    def add_vec3edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec3Edit: ...

    def add_vec4edit(self, values: Annotated[NDArray[numpy.float32], dict(shape=(None,))]) -> Vec4Edit: ...

    def add_plot(self) -> Plot: ...

    def add_vec2pad(self) -> Vec2Pad: ...

    def add_treeview(self) -> TreeView: ...

    def add_table(self) -> Table: ...

    def add_propertygrid(self) -> PropertyGrid: ...

    def add_iconbutton(self, icon: Icon) -> IconButton: ...

    def add_toolbar(self) -> Toolbar: ...

    def add_menubar(self) -> MenuBar: ...

    def add_coloredit(self, color: Color = ...) -> ColorEdit: ...

    def add_segmented(self) -> Segmented: ...

    def add_groupbox(self, title: str) -> GroupBox: ...

    def add_searchbox(self) -> SearchBox: ...

    def add_statusbar(self) -> StatusBar: ...

    def add_logview(self) -> LogView: ...

    def add_imageview(self) -> ImageView: ...

    def add_compareview(self) -> CompareView: ...

    def add_progressbar(self) -> ProgressBar: ...

    def add_spinner(self) -> Spinner: ...

    def add_textfield(self) -> TextField: ...

    def add_textarea(self) -> TextArea: ...

    def add_scrollarea(self) -> ScrollArea: ...

    def add_listview(self) -> ListView: ...

    def add_tabs(self) -> Tabs: ...

    def add_dropdown(self) -> Dropdown: ...

    def add_dropzone(self, title: str = 'Drop files here') -> DropZone: ...

    def add_image(self, name: str) -> Image: ...

    def add_splitter(self, vertical: bool = False) -> Splitter: ...

    def set_text(self, text: str) -> StatusBar: ...

    @property
    def text(self) -> str: ...

    def show_message(self, message: str, seconds: float = 3.0) -> StatusBar:
        """Transient message; the base text returns once it expires."""

class LogView(Widget):
    def __init__(self, id: str = '') -> None: ...

    class Level(enum.Enum):
        Info = 0

        Success = 1

        Warning = 2

        Error = 3

    def set_scrollback(self, value: int) -> LogView: ...

    @property
    def scrollback(self) -> int:
        """Lines scrolled back from the newest (0 = following the tail)."""

    def log(self, level: LogView.Level, text: str) -> LogView: ...

    def clear(self) -> LogView: ...

    @property
    def line_count(self) -> int: ...

class Toast(Widget):
    def __init__(self, text: str, id: str = '') -> None: ...

    def set_icon(self, icon: Icon) -> Toast:
        """Usually pushed with Context.push_toast, which owns the toast."""

class FileBrowser(Dialog):
    def __init__(self, mode: FileBrowser.Mode, title: str = '', id: str = '') -> None: ...

    class Mode(enum.Enum):
        Open = 0

        Save = 1

        Folder = 2

    def on_pick(self, value: Callable[[str], None]) -> FileBrowser: ...

    def set_filters(self, value: Sequence[str]) -> FileBrowser: ...

    def set_show_hidden(self, value: bool) -> FileBrowser: ...

    def set_multiple(self, value: bool) -> FileBrowser: ...

    def on_pick_many(self, value: Callable[[Sequence[str]], None]) -> FileBrowser: ...

    def set_path(self, dir: str) -> FileBrowser: ...

    @property
    def path(self) -> str: ...

    def selection(self) -> str:
        """
        path()/selection(): current directory and the picked file ('' when nothing is chosen).
        """

    def selections(self) -> list[str]:
        """Every chosen path (several with set_multiple); [] when none."""

    @property
    def multiple(self) -> bool: ...

    @property
    def filters(self) -> list[str]: ...

    @property
    def show_hidden(self) -> bool: ...

    @property
    def mode(self) -> FileBrowser.Mode: ...

    def commit(self) -> bool:
        """
        Pick the selection as the Open/Save button does; False when nothing is chosen (a selected directory is entered instead).
        """

    @property
    def list(self) -> ListView: ...

    @property
    def list_scroll(self) -> ScrollArea: ...

    @property
    def name_field(self) -> TextField: ...

    @property
    def open_button(self) -> Button: ...

def show_file_dialog(ctx: Context, done: Callable[[Sequence[str]], None] | None, *, mode: FileBrowser.Mode = FileBrowser.Mode.Open, title: str = '', start_dir: str = '', default_name: str = '', filters: Sequence[FileFilter | tuple[str, Sequence[str]]] = [], multiple: bool = False) -> FileBrowser:
    """
    Ask for files or a folder: the host's chooser when one is set (Context.use_native_file_dialogs / attach_services), else a modal FileBrowser. done(paths) runs once on the UI thread ([] = cancelled). Returns the FileBrowser when one opened at once, else None.
    """

class ImageView(Widget):
    def __init__(self, id: str = '') -> None: ...

    def set_pixels(self, pixels: Annotated[NDArray[numpy.uint8], dict(shape=(None, None, None), writable=False)]) -> ImageView: ...

    def set_file(self, path: str) -> bool: ...

    @property
    def zoom(self) -> float: ...

    @property
    def pan(self) -> Vec2: ...

    @property
    def width(self) -> int: ...

    @property
    def height(self) -> int: ...

class DropZone(Widget):
    """
    A dashed box to drop files on, or click (Enter / Space) to choose them with show_file_dialog. on_files(paths) gets at least one path.
    """

    def set_title(self, value: str) -> DropZone: ...

    def set_hint(self, value: str) -> DropZone: ...

    def set_patterns(self, value: Sequence[str]) -> DropZone: ...

    def set_multiple(self, value: bool) -> DropZone: ...

    def set_mode(self, value: FileBrowser.Mode) -> DropZone: ...

    def set_dialog_title(self, value: str) -> DropZone: ...

    def on_files(self, value: Callable[[Sequence[str]], None]) -> DropZone: ...

    @property
    def title(self) -> str: ...

    @property
    def hint(self) -> str: ...

    @property
    def patterns(self) -> list[str]: ...

    @property
    def multiple(self) -> bool: ...

    @property
    def mode(self) -> FileBrowser.Mode: ...

    @property
    def drag_over(self) -> bool:
        """True while files are dragged over it."""

    def browse(self) -> None:
        """Open the chooser, as a click does."""

class CompareView(Widget):
    def __init__(self, id: str = '') -> None: ...

    def set_pixels_a(self, pixels: Annotated[NDArray[numpy.uint8], dict(shape=(None, None, None), writable=False)]) -> CompareView:
        """Both images stretch over the full view; A fills [0, fraction]."""

    def set_pixels_b(self, pixels: Annotated[NDArray[numpy.uint8], dict(shape=(None, None, None), writable=False)]) -> CompareView: ...

    def set_fraction(self, fraction: float) -> CompareView: ...

    @property
    def fraction(self) -> float: ...

class Theme:
    def __init__(self) -> None: ...

    @property
    def scale(self) -> float: ...

    @scale.setter
    def scale(self, arg: float, /) -> None: ...

    @property
    def background(self) -> Color: ...

    @background.setter
    def background(self, arg: Color, /) -> None: ...

    @property
    def surface(self) -> Color: ...

    @surface.setter
    def surface(self, arg: Color, /) -> None: ...

    @property
    def surface_alt(self) -> Color: ...

    @surface_alt.setter
    def surface_alt(self, arg: Color, /) -> None: ...

    @property
    def border(self) -> Color: ...

    @border.setter
    def border(self, arg: Color, /) -> None: ...

    @property
    def text(self) -> Color: ...

    @text.setter
    def text(self, arg: Color, /) -> None: ...

    @property
    def text_dim(self) -> Color: ...

    @text_dim.setter
    def text_dim(self, arg: Color, /) -> None: ...

    @property
    def accent(self) -> Color: ...

    @accent.setter
    def accent(self, arg: Color, /) -> None: ...

    @property
    def accent_text(self) -> Color: ...

    @accent_text.setter
    def accent_text(self, arg: Color, /) -> None: ...

    @property
    def danger(self) -> Color: ...

    @danger.setter
    def danger(self, arg: Color, /) -> None: ...

    @property
    def success(self) -> Color: ...

    @success.setter
    def success(self, arg: Color, /) -> None: ...

    @property
    def warning(self) -> Color: ...

    @warning.setter
    def warning(self, arg: Color, /) -> None: ...

    @property
    def radius(self) -> float: ...

    @radius.setter
    def radius(self, arg: float, /) -> None: ...

    @property
    def border_width(self) -> float: ...

    @border_width.setter
    def border_width(self, arg: float, /) -> None: ...

    @property
    def gap(self) -> float: ...

    @gap.setter
    def gap(self, arg: float, /) -> None: ...

    @property
    def base_font_px(self) -> float: ...

    @base_font_px.setter
    def base_font_px(self, arg: float, /) -> None: ...

    @property
    def small_font_px(self) -> float: ...

    @small_font_px.setter
    def small_font_px(self, arg: float, /) -> None: ...

    @property
    def large_font_px(self) -> float: ...

    @large_font_px.setter
    def large_font_px(self, arg: float, /) -> None: ...

    def hover(self, base: Color) -> Color: ...

    def press(self, base: Color) -> Color: ...

    def dimmed(self, base: Color) -> Color: ...

    @staticmethod
    def dark() -> Theme: ...

    @staticmethod
    def light() -> Theme: ...

    @staticmethod
    def nord() -> Theme: ...

    @staticmethod
    def dracula() -> Theme: ...

    @staticmethod
    def gruvbox() -> Theme: ...

    @staticmethod
    def mocha() -> Theme: ...

    @staticmethod
    def solarized() -> Theme: ...

    @staticmethod
    def phosphor() -> Theme: ...

class ThemePreset:
    @property
    def name(self) -> str: ...

    def make(self) -> Theme: ...

def use_theme(into: Theme, preset: Theme) -> None: ...

def apply_preset(theme: Theme, index: int) -> None: ...

def theme_presets() -> list[ThemePreset]:
    """Built-in presets in display order."""

def shortcut_label(key: Key, mods: int, context: Context | None = None) -> str:
    """
    Menu hint text: "Ctrl+Shift+S", "Cmd+S", "Alt+Left" -- plain ASCII
    on every platform. ``context`` is accepted for compatibility and unused.
    """

def paint_icon(list: DrawList, icon: Icon, area: Rect, color: Color, thickness: float = 0.0) -> None:
    """
    Draw built-in `icon` centered in `area` in `color` (thickness 0 = legible default) - in a custom widget's paint() or an icon painter.
    """

def icon_name(icon: Icon) -> str:
    """The icon's snake_case name, e.g. 'more_horizontal'."""

def find_system_font() -> str:
    """First system TTF that opens (best-effort; '' if none)."""

def find_system_font_face(role: str = 'sans', style: FontStyle = FontStyle.Regular) -> SystemFont:
    """
    Installed font for a role ("sans" or "mono") and style; falsy if none.
    Pass it on: ctx.add_font("mono", f.path, style, f.face).
    """
