package {
 import flash.display.*;
 import flash.events.*;
 import flash.net.*;
 import flash.geom.*;
 import flash.system.*;
 import flash.media.*;
 import flash.utils.*;

 [SWF(width="512",height="480",frameRate="60",backgroundColor="#666666")]
 public class Probe extends Sprite {
    private var loader:Loader = new Loader();
    private var port:String, index:int, mode:String, domain:ApplicationDomain;
    private var level:Object, player:Object, gs:Object;
    private var step:int, age:int, frame:int, started:int, previous:int=-1;
    private var packet:ByteArray = new ByteArray();
    private var canvas:BitmapData = new BitmapData(512,480,false);
    private var actor:BitmapData = new BitmapData(160,112,false,0);
    private var cloneSprite:DisplayObject;
    private var pending:int;
    public function Probe() {
        var base:String=loaderInfo.url.split("?")[0];
        port=base.substring(0,base.lastIndexOf("/")+1);
        index=int(loaderInfo.parameters.hero);
        mode=String(loaderInfo.parameters.mode);
        stage.quality=StageQuality.LOW;
        stage.scaleMode=StageScaleMode.NO_SCALE;
        stage.align=StageAlign.TOP_LEFT;
        SoundMixer.soundTransform=new SoundTransform(0);
        domain=ApplicationDomain.currentDomain;
        loader.contentLoaderInfo.uncaughtErrorEvents.addEventListener(UncaughtErrorEvent.UNCAUGHT_ERROR,err);
        loaderInfo.uncaughtErrorEvents.addEventListener(UncaughtErrorEvent.UNCAUGHT_ERROR,err);
        post("start",Capabilities.version+" "+loaderInfo.url);
        addChild(loader);
        loader.load(new URLRequest(port+"original.swf"),new LoaderContext(false,domain));
        addEventListener(Event.ENTER_FRAME,tick,false,-100);
    }
    private function err(e:UncaughtErrorEvent):void {
        e.preventDefault();
        post("error",String(e.error)+" step="+step+" f="+frame);
        removeEventListener(Event.ENTER_FRAME,tick);
    }
    private function post(tag:String,data:*):void {
        var req:URLRequest=new URLRequest(port+index+"/"+mode+"/"+tag);
        req.method="POST";
        req.contentType="application/octet-stream";
        if(data is String){var b:ByteArray=new ByteArray();b.writeUTFBytes(data);data=b;}
        req.data=data;
        var out:URLLoader=new URLLoader();
        pending++;
        out.addEventListener(Event.COMPLETE,function(e:Event):void{pending--;});
        out.addEventListener(IOErrorEvent.IO_ERROR,function(e:Event):void{pending--;});
        out.load(req);
    }
    private function cls(name:String):Object {
        return domain.getDefinition("com.smbc."+name);
    }
    private function snap(note:String):void {
        canvas.fillRect(canvas.rect,0x666666);
        canvas.draw(stage);
        var data:ByteArray=canvas.getPixels(canvas.rect);
        if(player){
            actor.fillRect(actor.rect,0x666666);
            // endReplaceColor clears level.playerGraphic. updClone reuses the
            // original Bitmap on subsequent pickups without republishing it.
            if(level.playerGraphic) cloneSprite=level.playerGraphic;
            var sprite:DisplayObject=player.visible ? DisplayObject(player) : cloneSprite;
            if(sprite && sprite.visible && sprite.stage){
                var m:Matrix=sprite.transform.concatenatedMatrix;
                var origin:Point=player.localToGlobal(new Point());
                m.tx=80+Math.round(m.tx-origin.x);
                m.ty=96+Math.round(m.ty-origin.y);
                actor.draw(sprite,m);
            }
            data.writeBytes(actor.getPixels(actor.rect));
        }
        data.compress();
        packet.writeUTF(note);
        packet.writeUnsignedInt(data.length);
        packet.writeBytes(data);
        if(packet.length>8000000) flush();
    }
    private function flush():void {
        if(!packet.length) return;
        post("frames",packet);
        packet=new ByteArray();
    }
    private function key(code:int,down:Boolean):void {
        stage.dispatchEvent(new KeyboardEvent(down?KeyboardEvent.KEY_DOWN:KeyboardEvent.KEY_UP,true,false,0,code));
    }
    private function pickup(flower:Boolean):void {
        var itemClass:Class=cls(flower?"pickups.FireFlower":"pickups.Mushroom") as Class;
        var item:Object=new itemClass();
        if(!flower)item.getMushroomInfo("red");
        item.x=player.x; item.y=player.y;
        level.addToLevelNow(item);
    }
    private function inputs(t:int):void {
        if(mode=="move"){
            if(previous<100 && t>=100)key(39,true);
            if(previous<600 && t>=600)key(39,false);
            if(previous<1100 && t>=1100)key(90,true);
            if(previous<1550 && t>=1550)key(90,false);
        }else if(mode=="shoot"){
            if(previous<150 && t>=150)key(88,true);
            if(previous<300 && t>=300)key(88,false);
        }else if(mode=="brick"){
            if(previous<150 && t>=150)key(90,true);
            if(previous<600 && t>=600)key(90,false);
        }else if(mode=="up"){
            if(previous<150 && t>=150)pickup(false);
            if(previous<1450 && t>=1450)pickup(true);
        }else if(mode=="pipe"){
            if(previous<150 && t>=150)key(40,true);
            if(previous<400 && t>=400)key(40,false);
            if(previous<2600 && t>=2600){
                player.x=player.nx=368; player.y=player.ny=416;
                player.vx=player.vy=0;
                player.setHitPoints(); player.setLastHitPointsToCurrent();
                key(39,true);
            }
            if(previous<3200 && t>=3200)key(39,false);
        }else if(mode=="flag" && previous<0){
            player.x=player.nx=6296; player.y=player.ny=300;
            player.onGround=false; player.vx=120; player.vy=0;
            player.setHitPoints(); player.setLastHitPointsToCurrent();
            key(39,true);
        }
        previous=t;
    }
    private function tick(e:Event):void {
        age++;
        if(step==0){
            if(age%60==0)post("waiting",String(loader.content)+" "+domain.hasDefinition("com.smbc.SuperMarioBrosCrossover"));
            if(!domain.hasDefinition("com.smbc.SuperMarioBrosCrossover"))return;
            if(!cls("SuperMarioBrosCrossover").game)return;
            step=1;age=0;
        }else if(step==1 && age>18){
            post("status","title "+cls("screens.TitleScreen").instance+" stage "+cls("SuperMarioBrosCrossover").game.stage+" children "+cls("SuperMarioBrosCrossover").game.numChildren+" outer "+loader.content+" frames "+Object(loader.content).currentFrame+" "+stage.numChildren);
            if(!cls("screens.TitleScreen").instance){age=0;return;}
            snap("-1 title");
            step=11;
            gs=cls("managers.GameStateManager").GS_MNGR;
            var stat:Object=cls("managers.StatManager").STAT_MNGR;
            var id:int=[2,1,0,5,3,4][index];
            stat.resetAllStats();
            stat.curCharNum=id;
            if(mode=="boss")stat.curLev="6-4a";
            var power:int = mode=="shoot" ? 3 : 1;
            if((mode=="flag" || mode=="pipe" || mode=="boss") && loaderInfo.parameters.power) power=int(loaderInfo.parameters.power);
            stat.writePlayerStats(id,power,0);
            step=12;
            cls("managers.TutorialManager").TUT_MNGR.tutorialsEnabled=false;
            cls("screens.TitleScreen").instance.cleanUp();
            step=13;
            cls("managers.ScreenManager").SCRN_MNGR.preLevelScreenFinished();
            step=2;age=0;
        }else if(step==2){
            level=cls("level.Level").levelInstance;
            if(!level || !level.player || !level.LOOP_TMR.running)return;
            player=level.player;
            if(mode=="boss"){
                var boss:Object=level.bowser;
                var msg:String="world="+level.worldNum+" hp="+boss.health+" power="+player.pState;
                if(index==2){
                    var enemyClass:Class=cls("enemies.Goomba") as Class;
                    var enemy:Object=new enemyClass("enemyGoomba");
                    enemy.x=250;enemy.y=200;
                    level.addToLevelNow(enemy);
                    var bulletClass:Class=cls("projectiles.BillBullet") as Class;
                    msg+=" Goomba="+enemy.health;
                    for(var n:int=0;n<4;n++){
                        var bullet:Object=new bulletClass();
                        enemy.confirmedHitProj(bullet);
                        msg+=" -"+bullet.damageAmt+"="+enemy.health;
                    }
                }
                post("combat",msg);
                snap("0 boss");flush();frame=1;step=4;return;
            }
            var x0:int=mode=="pipe"?1824:mode=="brick"?528:mode=="flag"?6280:mode=="move"?96:208;
            player.x=player.nx=x0; player.y=player.ny=mode=="pipe"?288:416;
            player.setHitPoints(); player.setLastHitPointsToCurrent();
            level.x=Math.min(0,256-x0);
            level.bg.x=-level.x; // Level.scrollScreen moves the HUD and sky oppositely.
            step=3;age=0;
        }else if(step==3){
            if(age<24){if(mode=="brick")level.destroyAllEnemiesOnScreen();return;}
            if(mode=="pipe"){
                level=cls("level.Level").levelInstance;
                if(!level || !level.player || !level.LOOP_TMR.running)return;
                player=level.player;
            }
            if(!frame)started=getTimer();
            var t:int=getTimer()-started;
            inputs(t);
            var pt:Point=player.localToGlobal(new Point());
            snap([frame,t,gs.gameState,player.cState,player.currentLabel,player.currentFrame,
                player.nx,player.ny,pt.x,pt.y,player.scaleX,player.visible,player.pState,level.dt,
                player.onGround,player.vx,player.vy,player.replaceColor,level.LOOP_TMR.currentCount,
                level.PLAYER_PROJ_DCT.length,level.x,Boolean(cloneSprite && cloneSprite.stage),level.areaStr,player.height,player.hTop,player.hLft].join(" "));
            frame++;
            if(t>=(mode=="pipe"?5700:mode=="flag"?4700:mode=="move"?2650:mode=="up"?2750:1250)){
                flush();step=4;age=0;
            }
        }else if(step==4 && !pending){
            post("done",String(frame));step=5;age=0;
        }else if(step==5 && !pending){fscommand("quit");}
    }
 }
}
