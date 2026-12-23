// Instrument only timeline frame 2 in a temporary copy. Keep all original game classes.
function send(name,info,im){
    var v=new LoadVars();
    v.info=info;
    if(im!=undefined){
        v.w=im.width;
        v.h=im.height;
        var a=[];
        var last=0;
        var count=0;
        for(var y=0;y<im.height;y++){
            for(var x=0;x<im.width;x++){
                var p=im.getPixel32(x,y);
                if(p!=last){
                    if(count>0)a.push(count+":"+last);
                    count=0;
                    last=p;
                }
                count++;
            }
        }
        a.push(count+":"+last);
        v.pixels=a.join(",");
    }
    v.sendAndLoad("URL"+name,new LoadVars(),"POST");
}
function shot(name){
    var im=new flash.display.BitmapData(320,240,false,0);
    im.draw(_root);
    send(name,main.g_systimer+":"+glb.stats+":"+_root._currentframe,im);
    im.dispose();
}
function glb_update(){
    main.g_systimer++;
    probe();
}
var glb=new CGLOBAL();
glb.initGlobal();
onEnterFrame=glb_update;
