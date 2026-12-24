onClipEvent(enterFrame){
   if(_global.daygo == true)
   {
      count++;
      if(count > countto)
      {
         this._parent.attachMovie("flamesprite","flamesprite" + this._parent.num,this._parent.num);
         this._parent["flamesprite" + this._parent.num]._x = this._parent.arm._x + Math.sin((- this._parent.arm._rotation + 90) * 0.01745) * 110;
         this._parent["flamesprite" + this._parent.num]._y = this._parent.arm._y + Math.cos((- this._parent.arm._rotation + 90) * 0.01745) * 110;
         this._parent["flamesprite" + this._parent.num].xspeed = Math.sin((- this._parent.arm._rotation + 90) * 0.01745);
         this._parent["flamesprite" + this._parent.num].yspeed = Math.cos((- this._parent.arm._rotation + 90) * 0.01745);
         this._parent.num++;
         count = 0;
      }
      dmgcount++;
      if(dmgcount > dmgto)
      {
         _global.dmghouse(_global.termdmg);
         dmgcount = 0;
      }
   }
}
