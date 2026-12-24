import flash.display.BitmapData;
import flash.display.DisplayObject;
import flash.display.InteractiveObject;
import flash.display.Loader;
import flash.display.Sprite;
import flash.events.Event;
import flash.events.MouseEvent;
import flash.geom.Point;
import flash.geom.Rectangle;
import flash.net.URLLoader;
import flash.net.URLLoaderDataFormat;
import flash.net.URLRequest;
import flash.net.URLRequestMethod;
import flash.system.LoaderContext;
import flash.utils.ByteArray;

// Hidden-desktop capture shell for an AS3 SWF.
// Loads the movie, snapshots it from inside the player (BitmapData.draw, no DWM
// needed) and POSTs raw RLE pixels to http://127.0.0.1:8712/shot/<name>.
// Control comes from GET /cmd?f=<frame>: "click x y" / "move x y" / "key code" /
// "cap name" / "quit".
class Shell extends Sprite {
    static inline var BASE = "http://127.0.0.1:8712";
    static inline var W = 700;
    static inline var H = 600;

    var game: Loader;
    var bd: BitmapData;
    var frame = 0;
    var stopped = false;
    var busy = false;
    var autoUntil = 1800;
    var captures = 0;

    public function new() {
        super();
        bd = new BitmapData(W, H, false, 0xFF000000);
        game = new Loader();
        game.contentLoaderInfo.addEventListener(Event.COMPLETE, function(_) {
            log("load complete kids=" + game.numChildren);
        });
        game.contentLoaderInfo.addEventListener(flash.events.IOErrorEvent.IO_ERROR, function(e:flash.events.IOErrorEvent) {
            log("load ioerror " + e.text);
        });
        game.contentLoaderInfo.addEventListener(flash.events.SecurityErrorEvent.SECURITY_ERROR, function(e) {
            log("load securityerror " + e);
        });
        game.contentLoaderInfo.addEventListener(Event.INIT, function(_) log("load init"));
        game.contentLoaderInfo.addEventListener(Event.OPEN, function(_) log("load open"));
        game.contentLoaderInfo.uncaughtErrorEvents.addEventListener(flash.events.UncaughtErrorEvent.UNCAUGHT_ERROR,
            function(e:flash.events.UncaughtErrorEvent) log("uncaught " + e.error + " @ " + e.errorID));
        game.load(new URLRequest(BASE + "/game.swf"), new LoaderContext());
        addChild(game);
        log("shell up");
        addEventListener(Event.ENTER_FRAME, tick);
    }

    function tick(_): Void {
        if (stopped) return;
        frame++;
        if (frame == 30 || frame == 60 || frame == 120 || frame == 240 || frame == 480) capture("t" + Std.string(Std.int(frame / 30)));
        if (frame == 45 || frame == 90 || frame == 180)
            log("bytes " + game.contentLoaderInfo.bytesLoaded + "/" + game.contentLoaderInfo.bytesTotal
                + " url=" + game.contentLoaderInfo.loaderURL);
        poll();
    }

    function poll(): Void {
        if (busy) return;
        busy = true;
        var u = new URLLoader();
        u.dataFormat = URLLoaderDataFormat.TEXT;
        u.addEventListener(Event.COMPLETE, function(_) {
            busy = false;
            run(u.data);
        });
        u.addEventListener(flash.events.IOErrorEvent.IO_ERROR, function(_) {
            busy = false;
        });
        u.load(new URLRequest(BASE + "/cmd?f=" + frame));
    }

    function run(txt: String): Void {
        if (txt == null) return;
        txt = StringTools.trim(txt);
        if (txt.length == 0) return;
        var did = false;
        for (line in txt.split("\n")) {
            line = StringTools.trim(line);
            if (line.length == 0) continue;
            var p = line.split(" ");
            switch (p[0]) {
                case "click":
                    var x = Std.parseFloat(p[1]);
                    var y = Std.parseFloat(p[2]);
                    pointer(x, y);
                    did = true;
                case "move":
                    pointer(Std.parseFloat(p[1]), Std.parseFloat(p[2]));
                case "key":
                    var code = Std.parseInt(p[1]);
                    stage.dispatchEvent(new flash.events.KeyboardEvent(flash.events.KeyboardEvent.KEY_DOWN, true, false, 0, code));
                    stage.dispatchEvent(new flash.events.KeyboardEvent(flash.events.KeyboardEvent.KEY_UP, true, false, 0, code));
                    did = true;
                case "cap":
                    capture(p[1]);
                case "quit":
                    stopped = true;
                    capture("done");
                    return;
            }
        }
        if (did) capture("c" + Std.string(++captures));
    }

    function log(msg: String): Void {
        var req = new URLRequest(BASE + "/log");
        req.method = URLRequestMethod.POST;
        req.contentType = "text/plain";
        req.data = msg;
        var u = new URLLoader();
        u.load(req);
    }

    function pointer(x: Float, y: Float): Void {
        var objs = stage.getObjectsUnderPoint(new Point(x, y));
        var target: InteractiveObject = null;
        for (o in objs) {
            if (Std.isOfType(o, InteractiveObject)) target = cast o;
        }
        if (target == null) target = this;
        var mv = new MouseEvent(MouseEvent.MOUSE_MOVE, true, true, x, y, target);
        target.dispatchEvent(mv);
        target.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_DOWN, true, true, x, y, target));
        target.dispatchEvent(new MouseEvent(MouseEvent.MOUSE_UP, true, true, x, y, target));
        target.dispatchEvent(new MouseEvent(MouseEvent.CLICK, true, true, x, y, target));
    }

    function capture(name: String): Void {
        bd.fillRect(new Rectangle(0, 0, W, H), 0xFF000000);
        bd.draw(this);
        log("cap " + name + " f=" + frame + " kids=" + game.numChildren
            + " ck=" + (game.content == null ? -1 : cast(game.content, flash.display.DisplayObjectContainer).numChildren));
        var px = bd.getPixels(bd.rect);
        px.position = 0;
        var rle = new ByteArray();
        var n = W * H;
        var pairs = 0;
        var last: Int = 0;
        var cnt = 0;
        for (i in 0...n) {
            var c: Int = px.readUnsignedInt();
            if (i == 0) {
                last = c;
                cnt = 1;
            } else if (c == last && cnt < 0xFFFFF) {
                cnt++;
            } else {
                rle.writeUnsignedInt(cnt);
                rle.writeUnsignedInt(last);
                pairs++;
                last = c;
                cnt = 1;
            }
        }
        rle.writeUnsignedInt(cnt);
        rle.writeUnsignedInt(last);
        pairs++;
        var out = new ByteArray();
        out.writeShort(W);
        out.writeShort(H);
        out.writeInt(frame);
        out.writeUnsignedInt(pairs);
        out.writeBytes(rle);
        var req = new URLRequest(BASE + "/shot/" + name);
        req.method = URLRequestMethod.POST;
        req.contentType = "application/octet-stream";
        req.data = out;
        var u = new URLLoader();
        u.load(req);
    }
}

class Main {
    static function main() {
        var root: Sprite = cast flash.Lib.current;
        root.scaleX = 1;
        root.addChild(new Shell());
    }
}
