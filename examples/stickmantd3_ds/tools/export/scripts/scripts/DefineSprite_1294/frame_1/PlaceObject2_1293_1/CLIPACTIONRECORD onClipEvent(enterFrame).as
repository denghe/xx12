onClipEvent(enterFrame){
   if(_global.daygo == true)
   {
      count++;
      if(count > countto)
      {
         _root.attachMovie("twrflamesprite","flamesprite" + num + this._parent._parent._name,99898 + _global.pnum);
         _global.pnum++;
         _root["flamesprite" + num + this._parent._parent._name]._x = this._parent._parent._x + this.pointer._x * 0.2 + Math.sin((- this.pointer._rotation + 90) * 0.01745) - 13;
         _root["flamesprite" + num + this._parent._parent._name]._y = this._parent._parent._y + this.pointer._y * 0.2 + Math.cos((- this.pointer._rotation + 90) * 0.01745) - 27;
         _root["flamesprite" + num + this._parent._parent._name].xspeed = Math.sin((- this.pointer._rotation - 180) * 0.01745) * 0.5;
         _root["flamesprite" + num + this._parent._parent._name].yspeed = Math.cos((- this.pointer._rotation - 180) * 0.01745) * 0.5;
         num++;
         count = 0;
      }
      dmgcount++;
      if(dmgcount > 10 - this._parent.dmgto)
      {
         _global.flamefagtest(this._parent._parent._x,this._parent._parent._y,this._parent.dmg,this._parent.rad);
         dmgcount = 0;
      }
      this.play();
   }
   else
   {
      this.stop();
   }
}
