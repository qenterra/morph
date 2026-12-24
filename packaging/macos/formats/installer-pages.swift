import AppKit

// A single first-party mark sits in the lower-left margin, away from the
// native format choices and accessibility controls. Nothing sits behind
// the instructions. Both appearances use the same unaltered logo geometry.
guard CommandLine.arguments.count == 3 else {fatalError("usage: installer-pages.swift wordmark.svg resources")}
let args=CommandLine.arguments, output=URL(fileURLWithPath:CommandLine.arguments[2],isDirectory:true)
guard let wordmark=NSImage(contentsOfFile:args[1]) else{fatalError("Missing QenTerra wordmark")}
func brand(_ dark:Bool,_ name:String) throws {
    // At native size in points; do not allow artwork behind the step list.
    var page=CGRect(x:0,y:0,width:168,height:78)
    guard let pdf=CGContext(output.appendingPathComponent(name) as CFURL,mediaBox:&page,nil) else {fatalError("Cannot create installer art")}
    pdf.beginPDFPage(nil)
    NSGraphicsContext.saveGraphicsState()
    let g=NSGraphicsContext(cgContext:pdf,flipped:false);NSGraphicsContext.current=g;g.imageInterpolation = .high
    let brandRect=NSRect(x:39,y:24,width:90,height:30.7)
    if dark {
        let svg=try String(contentsOfFile:args[1],encoding:.utf8)
        let light=svg.replacingOccurrences(of:"#34332F",with:"#DBDAD2")
        guard let lightMark=NSImage(data:Data(light.utf8)) else {fatalError("Invalid mark")}
        lightMark.draw(in:brandRect)
    }else{wordmark.draw(in:brandRect)}
    NSGraphicsContext.restoreGraphicsState();pdf.endPDFPage();pdf.closePDF()
}
try brand(false,"morph-panel.pdf");try brand(true,"morph-panel-dark.pdf")
let page=NSMutableAttributedString(string:"")
func line(_ string:String,_ size:CGFloat,_ weight:NSFont.Weight = .regular,_ gap:CGFloat=0){
    let p=NSMutableParagraphStyle();p.paragraphSpacing=gap;p.lineSpacing=1
    page.append(NSAttributedString(string:string+"\n",attributes:[.font:NSFont.systemFont(ofSize:size,weight:weight),.paragraphStyle:p]))
}
line("Morph",28,.bold,0)
line("1.0.0    /    Apple silicon",10,.medium,16)
line("Keep one sound’s timing. Borrow the other’s tone.",15,.medium,10)
line("Load two recordings, listen in either direction and export the result as a WAV.",12,.regular,17)
line("Choose your format",12,.bold,3)
line("VST3 is selected by default. Choose Audio Unit for hosts that accept AU generators, or install both formats.",12,.regular,0)
func save(_ page:NSAttributedString,_ name:String)throws{
    try page.data(from:NSRange(location:0,length:page.length),documentAttributes:[.documentType:NSAttributedString.DocumentType.rtf]).write(to:output.appendingPathComponent(name))
}
try save(page,"welcome.rtf");page.mutableString.setString("")
line("Ready to load",22,.bold,10)
line("Open your host and rescan its plug-ins if Morph is not listed. Your selected formats are installed in the shared Audio/Plug-Ins folder.",12,.regular,12)
line("Load a file into A and another into B. Use Play to compare directions, then drag or save a WAV.",12,.regular,0)
try save(page,"conclusion.rtf")
