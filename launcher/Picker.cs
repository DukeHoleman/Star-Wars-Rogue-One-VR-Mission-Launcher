// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The window of Windows for opening files, used to choose a folder. .NET itself only offers the old tree.

using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace RogueOneVr
{
    static class Picker
    {
        [ComImport, Guid("DC1C5A9C-E88A-4DDE-A5A1-60F82A20AEF7")]
        class OpenDialog { }

        // The order of these is the order in Windows. Those that are not used only keep their place.
        [ComImport, Guid("42F85136-DB7E-439C-85F1-E4075D135FC8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        interface IFileDialog
        {
            [PreserveSig] int Show(IntPtr owner);
            void SetFileTypes(uint count, IntPtr types);
            void SetFileTypeIndex(uint index);
            void GetFileTypeIndex(out uint index);
            void Advise(IntPtr events, out uint cookie);
            void Unadvise(uint cookie);
            void SetOptions(uint options);
            void GetOptions(out uint options);
            void SetDefaultFolder(IShellItem item);
            void SetFolder(IShellItem item);
            void GetFolder(out IShellItem item);
            void GetCurrentSelection(out IShellItem item);
            void SetFileName([MarshalAs(UnmanagedType.LPWStr)] string name);
            void GetFileName(out IntPtr name);
            void SetTitle([MarshalAs(UnmanagedType.LPWStr)] string title);
            void SetOkButtonLabel([MarshalAs(UnmanagedType.LPWStr)] string text);
            void SetFileNameLabel([MarshalAs(UnmanagedType.LPWStr)] string text);
            void GetResult(out IShellItem item);
        }

        [ComImport, Guid("43826D1E-E718-42EE-BC55-A1E261C37BFE"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        interface IShellItem
        {
            void BindToHandler(IntPtr context, ref Guid handler, ref Guid kind, out IntPtr result);
            void GetParent(out IShellItem parent);
            void GetDisplayName(uint form, out IntPtr name);
        }

        [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
        static extern int SHCreateItemFromParsingName(string path, IntPtr context, ref Guid kind, out IShellItem item);

        const uint PickFolders = 0x20, OnlyFiles = 0x40, NoChange = 0x8, MustExist = 0x800, Path = 0x80058000;
        const int Cancelled = unchecked((int)0x800704C7);

        /// <summary>The folder that was chosen, or null.</summary>
        public static string Folder(Form owner, string title, string now)
        {
            if (Environment.OSVersion.Platform == PlatformID.Win32NT)
                try { return New(owner, title, now); }
                catch (COMException) { }
                catch (InvalidCastException) { }
            using (FolderBrowserDialog d = new FolderBrowserDialog())
            {
                d.ShowNewFolderButton = false;
                d.Description = title;
                if (Directory.Exists(now)) d.SelectedPath = now;
                return d.ShowDialog(owner) == DialogResult.OK ? d.SelectedPath : null;
            }
        }

        static string New(Form owner, string title, string now)
        {
            object made = new OpenDialog();
            try
            {
                IFileDialog d = (IFileDialog)made;
                uint options;
                d.GetOptions(out options);
                d.SetOptions(options | PickFolders | OnlyFiles | NoChange | MustExist);
                d.SetTitle(title);
                d.SetOkButtonLabel("Choose this folder");
                Guid kind = typeof(IShellItem).GUID;
                IShellItem item;
                // Begins where the last one was chosen.
                if (Directory.Exists(now) && SHCreateItemFromParsingName(System.IO.Path.GetFullPath(now), IntPtr.Zero, ref kind, out item) == 0) d.SetFolder(item);
                int answer = d.Show(owner == null ? IntPtr.Zero : owner.Handle);
                if (answer == Cancelled) return null;
                Marshal.ThrowExceptionForHR(answer);
                d.GetResult(out item);
                IntPtr name;
                item.GetDisplayName(Path, out name);
                try { return Marshal.PtrToStringUni(name); }
                finally { Marshal.FreeCoTaskMem(name); }
            }
            finally { Marshal.FinalReleaseComObject(made); }
        }
    }
}
