onClipEvent(load){
   function __f_click(eventObj)
   {
      _global.effects = this.selected;
      trace(_global.effects);
   }
   this.addEventListener("click",__f_click);
}
