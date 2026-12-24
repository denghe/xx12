onClipEvent(enterFrame){
   if(_global.daygo == true)
   {
      this.body.ass.clear();
      this.body.ass.lineStyle(13,0,100);
      this.body.ass.moveTo(this.frontleg._x - this.body.ass._x - this.body._x,this.frontleg._y - this.body.ass._y - this.body._y);
      this.body.ass.lineTo(0,0);
      this.body.ass.lineTo(this.backleg._x - this.body.ass._x - this.body._x,this.backleg._y - this.body.ass._y - this.body._y);
   }
}
