-- ArchicadToKeynote.applescript
-- Converts a folder of published Archicad PDFs or high-res images (PNG/JPG/TIFF)
-- into an editable Keynote (.key) or PowerPoint (.pptx) presentation.
-- Zero external dependencies (no Python / Xcode Command Line Tools required).

on run argv
	if (count of argv) >= 2 then
		set folderPath to item 1 of argv
		set outDeckPath to item 2 of argv
		set outFormat to ""
		if (count of argv) >= 3 then
			set outFormat to item 3 of argv
		end if
		my processPdfFolderPath(folderPath, outDeckPath, outFormat)
	else if (count of argv) = 1 then
		set folderPath to item 1 of argv
		my processPdfFolderPath(folderPath, "", "")
	else
		set chosenFolder to choose folder with prompt "Select the folder containing published Archicad PDFs:"
		my processPdfFolderPath(POSIX path of chosenFolder, "", "")
	end if
end run

on open droppedItems
	repeat with anItem in droppedItems
		set itemInfo to info for anItem
		if folder of itemInfo then
			my processPdfFolderPath(POSIX path of anItem, "", "")
		end if
	end repeat
end open

on basenameWithoutPdf(posixPath)
	set oldDelims to AppleScript's text item delimiters
	set AppleScript's text item delimiters to "/"
	set pathParts to text items of posixPath
	set fileName to item -1 of pathParts
	if (count of fileName) > 4 then
		set ext to text -4 thru -1 of fileName
		if ext is ".pdf" or ext is ".PDF" then
			set fileName to text 1 thru -5 of fileName
		end if
	end if
	set AppleScript's text item delimiters to oldDelims
	return fileName
end basenameWithoutPdf

on processPdfFolderPath(folderPosix, outDeckPosix, outFormat)
	-- Normalize trailing slash so `find` never produces double slashes (//)
	if folderPosix ends with "/" and (count of folderPosix) > 1 then
		set folderPosix to text 1 thru -2 of folderPosix
	end if
	
	set mediaListText to do shell script "/usr/bin/find " & quoted form of folderPosix & " -type f \\( -iname '*.pdf' -o -iname '*.png' -o -iname '*.jpg' -o -iname '*.jpeg' -o -iname '*.tif' -o -iname '*.tiff' \\) ! -name '.*' ! -path '*/_keynote_*' | /usr/bin/sed 's://*:/:g' | /usr/bin/sort -f"
	
	if mediaListText is "" then
		error "No PDF or image files were found in: " & folderPosix
	end if
	
	-- `paragraphs of` handles CR (\r) returned by `do shell script`, LF (\n), and CRLF (\r\n).
	set rawLines to paragraphs of mediaListText
	
	-- Place the original published files directly into Keynote (no `sips` rasterization!).
	-- macOS `sips` rasterizes PDFs at 72 DPI before scaling, which blurs thin CAD lines.
	-- Direct PDF preserves infinite vector sharpness; direct PNG/JPG/TIFF keeps Archicad's native DPI.
	set pdfItems to {}
	repeat with lineItem in rawLines
		set pStr to lineItem as text
		if pStr starts with "/" then
			try
				set mediaAlias to (POSIX file pStr) as alias
				set end of pdfItems to mediaAlias
			end try
		end if
	end repeat
	
	if (count of pdfItems) is 0 then
		error "Could not access any PDF or image files in: " & folderPosix
	end if
	
	tell application "Keynote"
		if outDeckPosix is "" then
			activate
		end if
		set newDoc to missing value
		try
			set newDoc to make new document with properties {document theme:theme "Basic White", width:1920, height:1080}
		on error
			try
				set newDoc to make new document with properties {document theme:theme "White", width:1920, height:1080}
			on error
				set newDoc to make new document with properties {width:1920, height:1080}
			end try
		end try
		
		tell newDoc
			set blankMaster to missing value
			try
				set blankMaster to master slide "Blank"
			on error
				try
					set blankMaster to last master slide
				end try
			end try
			
			set isFirstSlide to true
			set slidesAdded to 0
			
			repeat with pdfAlias in pdfItems
				if isFirstSlide then
					set targetSlide to current slide
					if blankMaster is not missing value then
						try
							set base slide of targetSlide to blankMaster
						end try
					end if
					try
						delete every iWork item of targetSlide
					end try
					set isFirstSlide to false
				else
					try
						if blankMaster is not missing value then
							set targetSlide to make new slide at end of slides with properties {base slide:blankMaster}
						else
							set targetSlide to make new slide at end of slides
						end if
					on error
						set targetSlide to make new slide at end of slides
					end try
				end if
				
				tell targetSlide
					-- Unlocked, freely movable/resizable/croppable drawing (no title text box)
					set imgItem to make new image with properties {file:pdfAlias}
					try
						set locked of imgItem to false
					end try
					try
						set imgW to width of imgItem
						set imgH to height of imgItem
						if imgW > 0 and imgH > 0 then
							set maxW to 1856
							set maxH to 1016
							set scaleW to maxW / imgW
							set scaleH to maxH / imgH
							if scaleW < scaleH then
								set fitScale to scaleW
							else
								set fitScale to scaleH
							end if
							set newW to round (imgW * fitScale)
							set newH to round (imgH * fitScale)
							set width of imgItem to newW
							set height of imgItem to newH
							set position of imgItem to {(1920 - newW) / 2, (1080 - newH) / 2}
						end if
					end try
				end tell
				
				set slidesAdded to slidesAdded + 1
			end repeat
			
			if slidesAdded > 0 then
				try
					set current slide to slide 1
				end try
			end if
		end tell
	end tell
	
	if slidesAdded > 0 then
		if outDeckPosix is not "" then
			set targetPosix to outDeckPosix
			set usePptx to (outFormat is "pptx") or (targetPosix ends with ".pptx") or (targetPosix ends with ".PPTX")
			if usePptx then
				if (targetPosix does not end with ".pptx") and (targetPosix does not end with ".PPTX") then
					set targetPosix to targetPosix & ".pptx"
				end if
			else
				if (targetPosix does not end with ".key") and (targetPosix does not end with ".KEY") then
					set targetPosix to targetPosix & ".key"
				end if
			end if
			set parentDir to do shell script "/usr/bin/dirname " & quoted form of targetPosix
			do shell script "/bin/mkdir -p " & quoted form of parentDir
			set saveRef to POSIX file targetPosix
			tell application "Keynote"
				if usePptx then
					export newDoc to saveRef as Microsoft PowerPoint
				else
					save newDoc in saveRef
				end if
				try
					close newDoc saving no
				end try
			end tell
		else
			set userChoice to button returned of (display dialog "Deck is ready (" & slidesAdded & " slides). What would you like to do?" buttons {"Open in Keynote", "Save .pptx", "Save .key"} default button "Save .key" with title "Send to Keynote")
			if userChoice is "Save .key" then
				set saveFile to choose file name with prompt "Save Keynote deck as:" default name "Archicad_Deck.key"
				set savePosix to POSIX path of saveFile
				if savePosix does not end with ".key" then
					set savePosix to savePosix & ".key"
				end if
				set saveRef to POSIX file savePosix
				tell application "Keynote"
					save newDoc in saveRef
					try
						close newDoc saving no
					end try
				end tell
				display dialog "Saved Keynote deck to:" & return & savePosix buttons {"OK"} default button "OK" with title "Send to Keynote"
			else if userChoice is "Save .pptx" then
				set saveFile to choose file name with prompt "Save PowerPoint deck as:" default name "Archicad_Deck.pptx"
				set savePosix to POSIX path of saveFile
				if savePosix does not end with ".pptx" then
					set savePosix to savePosix & ".pptx"
				end if
				set saveRef to POSIX file savePosix
				tell application "Keynote"
					export newDoc to saveRef as Microsoft PowerPoint
					try
						close newDoc saving no
					end try
				end tell
				display dialog "Saved PowerPoint deck to:" & return & savePosix buttons {"OK"} default button "OK" with title "Send to Keynote"
			else
				tell application "Keynote" to activate
			end if
		end if
	end if
end processPdfFolderPath
