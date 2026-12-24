onClipEvent(load){
   function __f_click(eventObj)
   {
      _global.octopussy = this.selected;
      _global.makeoctopussy();
      _root.select.start();
   }
   this.addEventListener("click",__f_click);
}
