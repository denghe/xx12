onClipEvent(load){
   function __f_keyDown(eventObj)
   {
      trace(this.value);
   }
   this.addEventListener("keyDown",__f_keyDown);
}
