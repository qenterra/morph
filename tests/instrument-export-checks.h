// Confirmed renders must preserve the sound and phrase selected at click time.
void queuedWavExports(const juce::File& dir){
 InstrumentProcessor p;
 const auto inputs=dir.getChildFile("inputs");require(inputs.createDirectory().wasOk(),"create source directory");
 const auto source=inputs.getChildFile("export-source.wav");
 morph::writeWav(source.getFullPathName().toStdString(),tone(397,12000));
 p.openSource(0,source);
 wait([&]{return p.readUI().ready&&!p.readUI().previewDirty;},"prepare queued export fixture");
 auto settings=p.readUI().settings;settings.playback=Playback::sustainLoop;settings.envelope.release=.01f;
 p.changeSettings(settings);
 std::array<juce::File,3> files;
 for(int i=0;i<3;++i){
   files[i]=dir.getChildFile("queued-"+juce::String(i)+".wav");
   p.exportSettings(60,1.f,.04f*(i+1));p.exportWav(files[i]);
 }
 p.removeSource(0); // Already-confirmed renders do not follow later source edits.
 wait([&]{return files.back().existsAsFile();},"last confirmed WAV did not finish");
 int frames=0;for(auto& file:files){
   require(file.existsAsFile(),"confirmed WAV silently lost");
   auto audio=morph::decode(file.getFullPathName().toStdString()).audio;
   require(audio&&audio->frames()>frames,"queued WAV lost its MIDI gate snapshot");frames=audio->frames();
 }

 p.openSource(0,source);wait([&]{return p.readUI().ready;},"reload WAV fixture");
 const auto recovery=dir.getChildFile("after-failure.wav");
 p.exportWav(dir.getChildFile("missing-folder/failed.wav"));p.exportWav(recovery);
 wait([&]{return recovery.existsAsFile();},"one failed export blocked the next");
 auto notice=p.readUI().exportMessage;
 require(notice.contains("failed.wav")&&!notice.contains("Saved"),"queued success concealed WAV write failure");
 // Verify file bytes, not just path strings or output notifications.
 juce::MemoryBlock original;require(source.loadFileAsData(original),"read original WAV");
 auto checkAlias=[&](const juce::File& alias){
   p.exportWav(alias);
   wait([&]{const auto m=p.readUI().exportMessage;
     return m.contains("not overwrite")||m=="Saved "+alias.getFileName()+"."||m.startsWith(alias.getFileName()+":");
   },"alias guard timed out");
   juce::MemoryBlock after;require(source.loadFileAsData(after)&&after==original,"export replaced a loaded WAV through a path alias");
   require(p.readUI().exportMessage.contains("not overwrite"),"an alias of a loaded source must be rejected");
 };
 #if !JUCE_WINDOWS
 // Creating symbolic links on Windows can require Developer Mode. The native
 // Windows suite still covers direct path and hard-link aliases on NTFS.
 const auto aliasDir=dir.getChildFile("source-folder-link");
 require(inputs.createSymbolicLink(aliasDir,false),"create source directory alias");
 checkAlias(aliasDir.getChildFile(source.getFileName()));
 #endif
 const auto hard=dir.getChildFile("hard-link.wav");
 const auto fsPath=[](const juce::File& f){auto s=f.getFullPathName().toStdString();return std::filesystem::path(std::u8string(s.begin(),s.end()));};
 std::error_code ec;std::filesystem::create_hard_link(fsPath(source),fsPath(hard),ec);
 require(!ec,"create source hard link");checkAlias(hard);
 p.exportWav(source);require(p.readUI().exportMessage.contains("not overwrite"),"overwriting a loaded source must be rejected");
 const auto retry=dir.getChildFile("retry.wav");require(retry.replaceWithText("replace this unrelated destination"),"prepare existing WAV destination");p.exportWav(retry);
 wait([&]{return p.readUI().exportMessage.contains("Saved retry.wav");},"successful retry did not clear the error");
 require(morph::decode(retry.getFullPathName().toStdString()).audio->frames()>0,"normal overwrite of unrelated destination not committed");

 // Selecting an existing destination as a source while it is queued must
 // abort the replacement, even after the export has already been accepted.
 const auto laterSource=dir.getChildFile("later-source.wav");
 morph::writeWav(laterSource.getFullPathName().toStdString(),tone(507,12000));
 juce::MemoryBlock before,after;require(laterSource.loadFileAsData(before),"read queued source");
 p.exportSettings(60,1.f,1.f);p.exportWav(laterSource);p.openSource(1,laterSource);
 wait([&]{return p.readUI().exportMessage.contains("not overwrite");},"destination became a source after confirmation but still exported");
 require(laterSource.loadFileAsData(after)&&after==before,"queued export replaced newly loaded source bytes");
 #if !JUCE_WINDOWS
 // Re-pointing the selected directory after confirmation must protect the
 // original pair as well, even if it is no longer the current patch.
 const auto other=dir.getChildFile("other");require(other.createDirectory().wasOk(),"create alternate destination");
 const auto link=dir.getChildFile("moveable-link");require(other.createSymbolicLink(link,false),"create output link");
 wait([&]{return p.readUI().ready;},"wait for updated sources");
 p.exportWav(link.getChildFile(source.getFileName()));
 require(link.deleteFile()&&inputs.createSymbolicLink(link,false),"repoint controlled output link");p.removeSource(0);
 wait([&]{return p.readUI().exportMessage.contains("not overwrite");},"queued snapshot source ceased to be protected");
 juce::MemoryBlock afterSwitch;require(source.loadFileAsData(afterSwitch)&&afterSwitch==original,"queued export replaced original source bytes");
 #endif

 // Saturate the worker and immediately destroy the instance. Active and waiting
 // jobs must not replace an old destination with a truncated file or outlive it.
 const auto teardownDir=dir.getChildFile("close-exports");require(teardownDir.createDirectory().wasOk(),"teardown fixture");
 constexpr int requests=8;
 std::array<juce::File,requests> destinations;
 {
   InstrumentProcessor closing;closing.openSource(0,source);
   wait([&]{return closing.readUI().ready;},"prepare closing fixture");
   closing.changeSettings(settings);closing.exportSettings(60,1.f,85.f);
   for(int i=0;i<requests;++i){destinations[i]=teardownDir.getChildFile("keep-"+juce::String(i)+".wav");require(destinations[i].replaceWithText("existing destination"),"write existing destination");}
   for(auto& dest:destinations)closing.exportWav(dest);
   require(closing.readUI().exportMessage.contains("Export queue full. Retry "+destinations.back().getFileName()),"queue overflow must identify the unaccepted file");
 }
 for(auto& dest:destinations)require(dest.loadFileAsString()=="existing destination","closing replaced an existing WAV with a partial export");
 require(teardownDir.getNumberOfChildFiles(juce::File::findFiles)==requests,"temporary export file left after processor teardown");
}
