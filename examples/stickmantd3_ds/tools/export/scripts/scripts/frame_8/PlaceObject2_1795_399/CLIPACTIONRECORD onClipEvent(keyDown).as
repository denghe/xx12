onClipEvent(keyDown){
   _root.stopsounds();
   _root["piano" + Key.getCode()].start();
   _root.M[_root.Mtimer] = true;
   trace("M[" + _root.Mtimer + "] = " + Key.getCode());
}
