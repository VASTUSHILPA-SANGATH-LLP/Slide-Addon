-- ArchicadToKeynote.applescript
-- Converts a folder of published Archicad PDFs into an editable Keynote presentation.
-- Zero external dependencies (no Python / Xcode Command Line Tools required).

on run argv
	if (count of argv) > 0 then
		set folderPath to item 1 of argv
		my processPdfFolderPath(folderPath)
	else
		set chosenFolder to choose folder with prompt "Select the folder containing published Archicad PDFs:"
		my processPdfFolderPath(POSIX path of chosenFolder)
	end if
end run

on open droppedItems
	repeat with anItem in droppedItems
		set itemInfo to info for anItem
		if folder of itemInfo then
			my processPdfFolderPath(POSIX path of anItem)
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

on processPdfFolderPath(folderPosix)
	-- Normalize trailing slash so `find` never produces double slashes (//)
	if folderPosix ends with "/" and (count of folderPosix) > 1 then
		set folderPosix to text 1 thru -2 of folderPosix
	end if
	
	set pdfListText to do shell script "/usr/bin/find " & quoted form of folderPosix & " -type f -iname '*.pdf' ! -name '.*' | /usr/bin/sed 's://*:/:g' | /usr/bin/sort -f"
	
	if pdfListText is "" then
		error "No PDF files were found in: " & folderPosix
	end if
	
	-- `paragraphs of` handles CR (\r) returned by `do shell script`, LF (\n), and CRLF (\r\n).
	set rawLines to paragraphs of pdfListText
	
	-- Pre-convert each PDF to a crisp, lossless high-res PNG via built-in macOS `sips`
	-- (4096px max edge -> sharp thin CAD lines and text with zero JPEG blur).
	-- Falls back to the original PDF if `sips` fails on any sheet.
	set pngDir to folderPosix & "/_keynote_png"
	do shell script "/bin/mkdir -p " & quoted form of pngDir
	
	set pdfItems to {}
	set usedNames to {}
	repeat with lineItem in rawLines
		set pStr to lineItem as text
		if pStr starts with "/" then
			set pdfBaseName to my basenameWithoutPdf(pStr)
			if pdfBaseName is "" then set pdfBaseName to "sheet"
			set outName to pdfBaseName
			set dupIdx to 2
			repeat while usedNames contains outName
				set outName to pdfBaseName & "_" & dupIdx
				set dupIdx to dupIdx + 1
			end repeat
			set end of usedNames to outName
			set pngPath to pngDir & "/" & outName & ".png"
			set chosenPath to pStr
			try
				do shell script "/usr/bin/sips -s format png -Z 4096 " & quoted form of pStr & " --out " & quoted form of pngPath & " >/dev/null 2>&1"
				set checkOk to do shell script "test -s " & quoted form of pngPath & " && echo OK || echo NO"
				if checkOk is "OK" then
					set chosenPath to pngPath
				end if
			end try
			try
				set mediaAlias to (POSIX file chosenPath) as alias
				set end of pdfItems to mediaAlias
			end try
		end if
	end repeat
	
	if (count of pdfItems) is 0 then
		error "Could not access any PDF files in: " & folderPosix
	end if
	
	tell application "Keynote"
		activate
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
		set userChoice to button returned of (display dialog "Keynote deck is ready (" & slidesAdded & " slides). Do you want to save the .key file or open it in Keynote?" buttons {"Open in Keynote", "Save .key File"} default button "Save .key File" with title "Send to Keynote")
		if userChoice is "Save .key File" then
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
		else
			tell application "Keynote" to activate
		end if
	end if
end processPdfFolderPath
